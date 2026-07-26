# 3. Recepción ESP-NOW

Todo lo que hace el coche empieza aquí: escuchando la radio. En este capítulo vemos
cómo el C3 se pone a la escucha, cómo reconoce a "su" emisora y por qué el código
que atiende cada paquete es tan corto.

## Qué es ESP-NOW (recordatorio rápido)

**ESP-NOW** es un protocolo de Espressif que usa la misma antena Wi-Fi del ESP32
pero **sin Wi-Fi de por medio**: no hay router, ni contraseña, ni conexión que
establecer. Es como gritar un mensaje corto directamente al otro chip por su nombre
(su dirección MAC). En la emisora se explica por qué gana al Bluetooth; aquí nos
centramos en el lado que **recibe**.

Lo bonito del receptor es que **no inicia nada**. Solo se prepara y se queda a la
espera:

```c
esp_now_init();
esp_now_register_recv_cb(on_data_recv);   // "cuando llegue algo, llama a esta función"
```

A partir de ahí, cada vez que entra un paquete por la antena, ESP-NOW llama solo a
`on_data_recv`. El coche no pregunta ni sondea: reacciona.

## La MAC: cómo la emisora sabe a quién hablarle

Cada ESP32 tiene una **dirección MAC** única, como una matrícula. En este proyecto
la emisora no manda los paquetes "a todo el que escuche", sino **directamente a la
MAC de este coche** (a esto se le llama *unicast*). Es más limpio y fiable que el
broadcast: solo habla con tu receptor.

¿Y cómo sabe la emisora cuál es tu MAC? Se la tienes que decir tú. Por eso el
receptor, nada más arrancar, **la imprime por el monitor**:

```c
uint8_t mac[6];
esp_wifi_get_mac(WIFI_IF_STA, mac);
ESP_LOGI(TAG, "MAC WiFi STA (esta es la que va en client_mac del emisor): "
              "%02X:%02X:%02X:%02X:%02X:%02X", ...);
```

El flujo de emparejamiento es sencillo:

```mermaid
flowchart LR
    A[Flasheas el receptor] --> B[Lees su MAC en el monitor]
    B --> C[La copias en client_mac<br/>del código de la emisora]
    C --> D[Reflasheas la emisora]
    D --> E[Ya se hablan solo entre ellos]
```

> **Es la MAC de la interfaz STA.** El receptor arranca el Wi-Fi en modo estación
> (`WIFI_MODE_STA`) y es esa MAC la que cuenta. Si por lo que sea cambias de placa,
> tendrás que actualizar `client_mac` en la emisora con la nueva.

## Long Range: los dos lados tienen que ir a juego

El receptor activa el modo **Long Range**, una variante de la radio de Espressif
que alcanza mucho más lejos a costa de ir más despacio (lo cual da igual, porque el
paquete es minúsculo):

```c
esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_LR);
```

> **Aviso de oro:** el Long Range **debe coincidir exactamente** con el de la
> emisora. Si un lado lo tiene y el otro no, **no se comunican**, aunque el resto
> del código esté perfecto. Es una de las causas más típicas de "no se hablan y no
> sé por qué". Si tocas esto, tócalo en las dos placas.

## Sin power save: recibir sin pestañear

Por defecto, el Wi-Fi del ESP32 ahorra energía "echando cabezaditas" (modem-sleep):
apaga la radio a ratitos para gastar menos. Para un coche de RC eso es veneno,
porque un paquete que llega mientras la radio duerme se pierde o se retrasa. Así que
lo desactivamos:

```c
esp_wifi_set_ps(WIFI_PS_NONE);   // nada de dormir: la radio siempre despierta
```

Gastamos un poco más, pero recibimos sin latencia y sin huecos. En un aparato que
gobierna un motor, la fiabilidad manda sobre el consumo.

## El callback: entra, copia y sale

Cuando llega un paquete, se ejecuta esta función. Fíjate en lo poco que hace:

```c
static void on_data_recv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
    if (len == sizeof(MensajeRadio)) {
        portENTER_CRITICAL(&rxMux);        // cerramos la puerta un instante
        memcpy(&estadoRx, data, sizeof(estadoRx));
        hayNuevas = true;
        ultimoPaquete = millis();          // apuntamos la hora de llegada (reloj del fail-safe)
        portEXIT_CRITICAL(&rxMux);
    }
}
```

Tres detalles que importan:

- **Comprueba el tamaño** (`len == sizeof(MensajeRadio)`). Si llega un paquete que
  no mide exactamente 3 bytes, lo ignora. Es una defensa barata contra basura o
  contra otro emisor que hable otro idioma.
- **Solo copia y marca.** No mueve el servo, no toca los LEDs, no hace cuentas. Ese
  trabajo lo hará la tarea de control. ¿Por qué? Porque este callback corre dentro
  de la tarea de Wi-Fi, y si se entretiene, la propia recepción de radio se
  resiente. Lo desarrollamos en [FreeRTOS](07-FREERTOS.md).
- **Apunta la hora** en `ultimoPaquete`. Ese sello de tiempo es el latido que
  vigila el [fail-safe](06-FAILSAFE.md): mientras siga actualizándose, el coche
  sabe que la emisora está viva.

El `portENTER_CRITICAL` / `portEXIT_CRITICAL` es una cerradura minúscula para que
la tarea de control no lea el estado justo mientras el callback lo está escribiendo.
Lo explicamos en [FreeRTOS](07-FREERTOS.md).

---

« [Anterior: Arquitectura](02-ARQUITECTURA.md) · [📚 Índice](README.md) · [Siguiente: PWM: servo y ESC »](04-PWM-SERVO-Y-ESC.md)
