#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_log.h"

// --- PERIFÉRICOS ---
#include "driver/ledc.h"   // PWM por hardware para servo y ESC
#include "led_strip.h"     // WS2812 por RMT (sustituye a FastLED)

// --- WIFI / ESP-NOW ---
#include "esp_wifi.h"
#include "esp_now.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "nvs_flash.h"

static const char *TAG = "receptor";

// =====================================================================
//  CONFIGURACIÓN  (portada del receptor Arduino)
// =====================================================================

// --- LED WS2812 ---
#define PIN_LED        1
#define NUM_LEDS       3
#define BRILLO         50            // 0-255, se escala a mano sobre led_strip

// --- SERVO de dirección (pulso 50 Hz) ---
#define PIN_SERVO      3
#define SERVO_US_MIN   500
#define SERVO_US_MAX   2500
#define SERVO_CENTRO   85            // "recto" hasta el primer paquete (= ANGULO_CENTRO del emisor); luego manda su trim

// --- ESC del motor (pulso 50 Hz) ---
#define PIN_ESC        2
#define ESC_US_MIN     1000
#define ESC_US_MAX     2000
#define ESC_NEUTRO     90            // valor 0-180 que el emisor manda como "parado"

// --- LEDC (generación de los pulsos) ---
#define LEDC_MODO         LEDC_LOW_SPEED_MODE   // el ESP32-C3 solo tiene low-speed
#define LEDC_TIMER_PWM    LEDC_TIMER_0
#define LEDC_RES_BITS     LEDC_TIMER_14_BIT     // 14 bits => 16384 pasos por periodo
#define LEDC_RES_N        14
#define LEDC_DUTY_FULL    (1u << LEDC_RES_N)    // cuenta que equivale al periodo completo
#define LEDC_FREQ_HZ      50
#define PERIODO_US        20000                 // 50 Hz = 20 ms
#define CH_SERVO          LEDC_CHANNEL_0
#define CH_ESC            LEDC_CHANNEL_1

// --- FAILSAFE ---
// Si pasan más de estos ms sin recibir un paquete, todo a posición segura. Con el
// emisor mandando a 50 Hz (cada 20 ms), 500 ms = ~25 paquetes perdidos = pérdida real.
#define FAILSAFE_MS       500

// --- Animación de LEDs ---
#define INTERVALO_PARPADEO 100
// Debe coincidir con el sentido del emisor: por defecto (emisor Normal) acelerar = pwm
// MAYOR que el neutro, así que false. Ponlo a true solo si activas MOTOR_INVERTIDO en el emisor.
#define THROTTLE_INVERTED  false     // false: pwm MAYOR que el neutro = acelerar

// --- Tarea de control ---
#define CONTROL_HZ        100        // 10 ms

// =====================================================================
//  ESTRUCTURA DE MENSAJE (idéntica al emisor)
// =====================================================================
// IDA (emisora -> coche). Devolvemos t_ms tal cual en la telemetría para medir el RTT.
typedef struct __attribute__((packed)) MensajeRadio {
  uint8_t  modo_conduccion;
  uint8_t  pwm_motor;
  uint8_t  angulo_servo;
  uint8_t  angulo_centro;   // trim del emisor: a dónde van las ruedas en failsafe
  uint32_t t_ms;            // marca de tiempo del emisor
} MensajeRadio;
_Static_assert(sizeof(MensajeRadio) == 8, "MensajeRadio debe medir lo mismo en el emisor");

// VUELTA (coche -> emisora). Telemetría a baja frecuencia. Idéntica a la del emisor.
typedef struct __attribute__((packed)) Telemetria {
  uint32_t t_ms_eco;        // eco del t_ms del último control recibido -> RTT
  int8_t   rssi_coche;      // RSSI (dBm) que ve el coche
} Telemetria;
_Static_assert(sizeof(Telemetria) == 5, "Telemetria debe medir lo mismo en el emisor");

// =====================================================================
//  VARIABLES GLOBALES
// =====================================================================
static led_strip_handle_t led_strip;

// Estado compartido: lo ESCRIBE el callback de ESP-NOW (tarea WiFi) y lo LEE la
// tarea de control. Se protege con un portMUX (igual que en el emisor).
static MensajeRadio estadoRx = { 0, ESC_NEUTRO, SERVO_CENTRO, SERVO_CENTRO, 0 };
static portMUX_TYPE rxMux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool hayNuevas = false;
// Marca de tiempo del último paquete (reloj del failsafe).
static volatile uint32_t ultimoPaquete = 0;

// Telemetría de vuelta hacia la emisora
static volatile uint32_t ultimo_t_ms = 0;    // t_ms del último control recibido (para el eco)
static volatile int8_t   ultimo_rssi = 0;    // RSSI del último control recibido
// shortcut: nos quedamos con el primer emisor válido hasta reiniciar. Evita obedecer a otro
// por accidente, pero no a quien falsifique la MAC: para eso, cifrar ESP-NOW.
static uint8_t emisora_mac[6];               // MAC del emisor, aprendida del propio paquete
static volatile bool emisora_conocida = false;

// =====================================================================
//  UTILIDADES
// =====================================================================
static uint32_t millis(void) {
    return (uint32_t)(esp_timer_get_time() / 1000ULL);
}

static long map_long(long x, long in_min, long in_max, long out_min, long out_max) {
    return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}

static long constrain_long(long x, long lo, long hi) {
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

// =====================================================================
//  SERVO / ESC  (LEDC)
// =====================================================================
// Convierte un ancho de pulso en microsegundos al 'duty' de LEDC y lo aplica.
static void pwm_pulso_us(ledc_channel_t canal, uint32_t us) {
    uint32_t duty = (uint32_t)(((uint64_t)us * LEDC_DUTY_FULL) / PERIODO_US);
    ledc_set_duty(LEDC_MODO, canal, duty);
    ledc_update_duty(LEDC_MODO, canal);
}

// angulo 0-180 -> pulso servo. (Reproduce ESP32Servo.write con attach 500..2500)
static void aplicar_servo(uint8_t angulo) {
    uint32_t us = (uint32_t)map_long(angulo, 0, 180, SERVO_US_MIN, SERVO_US_MAX);
    pwm_pulso_us(CH_SERVO, us);
}

// pwm 0-180 (90 = neutro) -> pulso ESC. (Reproduce ESP32Servo con attach 1000..2000)
static void aplicar_esc(uint8_t pwm) {
    uint32_t us = (uint32_t)map_long(pwm, 0, 180, ESC_US_MIN, ESC_US_MAX);
    pwm_pulso_us(CH_ESC, us);
}

static void init_pwm(void) {
    ledc_timer_config_t timer = {
        .speed_mode      = LEDC_MODO,
        .timer_num       = LEDC_TIMER_PWM,
        .duty_resolution = LEDC_RES_BITS,
        .freq_hz         = LEDC_FREQ_HZ,
        .clk_cfg         = LEDC_AUTO_CLK,
    };
    ledc_timer_config(&timer);

    ledc_channel_config_t canal_servo = {
        .gpio_num   = PIN_SERVO,
        .speed_mode = LEDC_MODO,
        .channel    = CH_SERVO,
        .timer_sel  = LEDC_TIMER_PWM,
        .duty       = 0,
        .hpoint     = 0,
    };
    ledc_channel_config(&canal_servo);

    ledc_channel_config_t canal_esc = {
        .gpio_num   = PIN_ESC,
        .speed_mode = LEDC_MODO,
        .channel    = CH_ESC,
        .timer_sel  = LEDC_TIMER_PWM,
        .duty       = 0,
        .hpoint     = 0,
    };
    ledc_channel_config(&canal_esc);

    // Posición segura de arranque
    aplicar_servo(SERVO_CENTRO);
    aplicar_esc(ESC_NEUTRO);
}

// =====================================================================
//  LEDS  (led_strip)
// =====================================================================
static inline uint8_t con_brillo(uint8_t v) {
    return (uint8_t)((int)v * BRILLO / 255);
}

static void leds_solidos(uint8_t r, uint8_t g, uint8_t b) {
    for (int i = 0; i < NUM_LEDS; i++) {
        led_strip_set_pixel(led_strip, i, con_brillo(r), con_brillo(g), con_brillo(b));
    }
    led_strip_refresh(led_strip);
}

// Devuelve el color RGB del modo (0 Eco/verde, 1 Normal/azul, 2 Sport/rojo).
static void color_de_modo(uint8_t modo, uint8_t *r, uint8_t *g, uint8_t *b) {
    if (modo == 0)      { *r = 0;   *g = 255; *b = 0;   }
    else if (modo == 1) { *r = 0;   *g = 0;   *b = 255; }
    else                { *r = 255; *g = 0;   *b = 0;   }
}

static void init_leds(void) {
    led_strip_config_t strip_config = { .strip_gpio_num = PIN_LED, .max_leds = NUM_LEDS };
    led_strip_rmt_config_t rmt_config = { .resolution_hz = 10 * 1000 * 1000 };
    led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip);
    led_strip_clear(led_strip);
}

// Convierte el pwm del ESC al 0..100 % de acelerador (respeta THROTTLE_INVERTED).
// Solo el lado "acelerar" sube; el otro lado (freno/atrás) se trata como ralentí.
static uint8_t throttle_desde_pwm(uint8_t pwm) {
    int delta, rango;
    if (THROTTLE_INVERTED) {
        delta = ESC_NEUTRO - (int)pwm;   // hacia 0 = acelerar
        rango = ESC_NEUTRO;
    } else {
        delta = (int)pwm - ESC_NEUTRO;   // hacia 180 = acelerar
        rango = 180 - ESC_NEUTRO;
    }
    if (delta <= 0 || rango <= 0) return 0;
    return (uint8_t)constrain_long((long)delta * 100 / rango, 0, 100);
}

// =====================================================================
//  CALLBACK ESP-NOW  (contexto tarea WiFi)  — mínimo y rápido
// =====================================================================
// ¿Nos fiamos de este paquete? Dirigido a nosotros (no broadcast), con valores posibles y
// de nuestra emisora. Lo que no pase por aquí tampoco cuenta para el failsafe.
static bool paquete_valido(const esp_now_recv_info_t *info, const MensajeRadio *m) {
    if (info->des_addr[0] & 0x01) return false;   // broadcast / multicast
    if (m->modo_conduccion > 2 || m->pwm_motor > 180 ||
        m->angulo_servo > 180 || m->angulo_centro > 180) return false;
    return !emisora_conocida || memcmp(info->src_addr, emisora_mac, 6) == 0;
}

static void on_data_recv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
    if (len == (int)sizeof(MensajeRadio)) {
        MensajeRadio m;
        memcpy(&m, data, sizeof(m));
        if (!paquete_valido(info, &m)) return;

        portENTER_CRITICAL(&rxMux);        // sección crítica: escritura atómica
        estadoRx = m;
        hayNuevas = true;
        ultimoPaquete = millis();          // reloj del failsafe: llegada real
        portEXIT_CRITICAL(&rxMux);

        ultimo_t_ms = m.t_ms;                                   // para el eco de latencia
        if (info->rx_ctrl) ultimo_rssi = info->rx_ctrl->rssi;   // RSSI de este paquete

        if (!emisora_conocida) {                                // aprende la MAC del emisor (una vez)
            memcpy(emisora_mac, info->src_addr, 6);
            emisora_conocida = true;
        }
    }
}

// =====================================================================
//  TAREA DE CONTROL  — aplica comandos, failsafe y LEDs
// =====================================================================
static void control_task(void *arg) {
    const TickType_t periodo = pdMS_TO_TICKS(1000 / CONTROL_HZ);
    TickType_t ultimaHora = xTaskGetTickCount();

    MensajeRadio estado = { 0, ESC_NEUTRO, SERVO_CENTRO, SERVO_CENTRO, 0 };
    bool enFailsafe = false;

    // Estado de la máquina de LEDs
    int modoPrevio = -1;
    uint8_t colorR = 0, colorG = 255, colorB = 0;   // Eco (verde) por defecto
    bool parpadeando = false;
    int contadorFases = 0;
    bool luzParpadeoOn = false;
    uint32_t tUltimoCambio = 0;
    int ledsPrevios = -1;

    while (1) {
        // 1) Copia segura del último comando
        bool nuevas = false;
        portENTER_CRITICAL(&rxMux);
        if (hayNuevas) {
            estado = estadoRx;
            hayNuevas = false;
            nuevas = true;
        }
        uint32_t ultimo = ultimoPaquete;
        portEXIT_CRITICAL(&rxMux);

        // Después de copiar 'ultimo': si llegara un paquete entre medias, la resta sin signo
        // se desbordaría y saltaría un failsafe falso.
        uint32_t ahora = millis();

        // 2) FAILSAFE: sin señal -> todo a posición segura y no seguimos
        if (ahora - ultimo > FAILSAFE_MS) {
            if (!enFailsafe) {
                enFailsafe = true;
                aplicar_esc(ESC_NEUTRO);
                aplicar_servo(estado.angulo_centro);   // recto según el trim del emisor
                parpadeando = false;
                led_strip_clear(led_strip);   // luces apagadas = "sin señal"
                ledsPrevios = -1;             // fuerza refrescar al recuperar señal
                ESP_LOGW(TAG, "FAILSAFE: sin senal del mando -> neutro");
            }
            vTaskDelayUntil(&ultimaHora, periodo);
            continue;
        }
        enFailsafe = false;

        // 3) Aplicar comando nuevo a los actuadores y detectar cambio de modo
        if (nuevas) {
            aplicar_servo(estado.angulo_servo);
            aplicar_esc(estado.pwm_motor);

            if (estado.modo_conduccion != modoPrevio) {
                modoPrevio = estado.modo_conduccion;
                color_de_modo(estado.modo_conduccion, &colorR, &colorG, &colorB);
                // Arrancamos el parpadeo (restamos el intervalo para pintar ya la 1ª fase)
                parpadeando = true;
                contadorFases = 0;
                luzParpadeoOn = true;
                tUltimoCambio = ahora - INTERVALO_PARPADEO;
            }
        }

        // 4) Máquina de estados visual (solo refresca cuando el frame cambia)
        if (parpadeando) {
            if (ahora - tUltimoCambio >= INTERVALO_PARPADEO) {
                tUltimoCambio = ahora;
                contadorFases++;
                if (luzParpadeoOn) leds_solidos(colorR, colorG, colorB);
                else               led_strip_clear(led_strip);
                luzParpadeoOn = !luzParpadeoOn;
                if (contadorFases >= 6) {
                    parpadeando = false;
                    ledsPrevios = -1;   // fuerza redibujar la barra de gas al salir
                }
            }
        } else {
            // Barra según cuánto aceleramos
            int ledsGas = (int)map_long(throttle_desde_pwm(estado.pwm_motor), 0, 100, 0, NUM_LEDS);
            ledsGas = (int)constrain_long(ledsGas, 0, NUM_LEDS);
            if (ledsGas != ledsPrevios) {
                ledsPrevios = ledsGas;
                led_strip_clear(led_strip);
                for (int i = 0; i < ledsGas; i++) {
                    led_strip_set_pixel(led_strip, i, con_brillo(colorR), con_brillo(colorG), con_brillo(colorB));
                }
                led_strip_refresh(led_strip);
            }
        }

        // 5) TELEMETRÍA DE VUELTA (~5 Hz): eco del t_ms + RSSI, para que la emisora
        //    calcule la latencia y muestre la señal. La MAC de la emisora la aprendimos
        //    del propio paquete recibido; la añadimos como peer una sola vez.
        static uint32_t tUltimaTelem = 0;
        static bool peerListo = false;
        if (emisora_conocida) {
            if (!peerListo) {
                esp_now_peer_info_t p = { 0 };
                memcpy(p.peer_addr, emisora_mac, 6);
                p.channel = 0;
                p.encrypt = false;
                if (esp_now_add_peer(&p) == ESP_OK || esp_now_is_peer_exist(emisora_mac)) {
                    peerListo = true;
                }
            }
            if (peerListo && (ahora - tUltimaTelem >= 200)) {
                tUltimaTelem = ahora;
                Telemetria t = { .t_ms_eco = ultimo_t_ms, .rssi_coche = ultimo_rssi };
                esp_now_send(emisora_mac, (uint8_t *)&t, sizeof(t));
            }
        }

        vTaskDelayUntil(&ultimaHora, periodo);
    }
}

// =====================================================================
//  WIFI / ESP-NOW
// =====================================================================
static void init_wifi_espnow(void) {
    esp_netif_init();
    esp_event_loop_create_default();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_start();

    // Sin power save: recepción sin latencia de modem-sleep.
    esp_wifi_set_ps(WIFI_PS_NONE);

    // Activa el modo Long Range, pero ESP-NOW sigue emitiendo a 1 Mbps (medido): para usar las
    // velocidades LR haría falta esp_now_set_peer_rate_config(). Igual en las dos placas.
    esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_LR);

    esp_now_init();
    esp_now_register_recv_cb(on_data_recv);

    // Imprimimos nuestra MAC WiFi STA para poder comprobarla contra 'client_mac' del emisor.
    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    ESP_LOGI(TAG, "MAC WiFi STA (esta es la que va en client_mac del emisor): %02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

// =====================================================================
//  APP MAIN
// =====================================================================
void app_main(void) {
    // NVS (WiFi guarda datos de calibración; con autolimpieza para evitar boot loops)
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    init_leds();
    init_pwm();
    init_wifi_espnow();

    ultimoPaquete = millis();   // evita disparar el failsafe nada más arrancar

    ESP_LOGI(TAG, "Receptor ESP-NOW (ESP-IDF) listo. A la espera de instrucciones...");

    xTaskCreate(control_task, "control_task", 4096, NULL, 5, NULL);
}
