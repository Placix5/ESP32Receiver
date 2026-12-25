# 7. FreeRTOS: un solo núcleo, dos trabajos

Por debajo de nuestro código, en el ESP32-C3 corre **FreeRTOS**, un sistema
operativo minúsculo pensado para tiempo real. Nos deja repartir el trabajo en
"tareas" que conviven. Pero aquí hay una diferencia importante con la emisora: **el
C3 tiene un solo núcleo**.

## Un núcleo para todo

El ESP32-S3 de la emisora tenía dos núcleos y podía clavar el USB en uno y dejar el
otro libre. El C3 no: tiene **un único procesador RISC-V** que lo hace *todo*
(atender el Wi-Fi, mover el servo, pintar los LEDs) turnándose muy rápido.

Eso obliga a ser cuidadoso: si una parte del programa acapara el núcleo, las demás
se resienten. Y lo más delicado que corre en ese núcleo es la **recepción de
radio**. Por eso todo el diseño gira en torno a **no entretener nunca al Wi-Fi**.

## Dos actores que se reparten el trabajo

El receptor separa el trabajo en dos piezas con responsabilidades muy distintas:

```mermaid
flowchart LR
    subgraph WiFi["Tarea de Wi-Fi (del sistema)"]
        CB["callback on_data_recv()<br/>entra, copia, sale"]
    end
    subgraph Control["control_task (nuestra, 100 Hz)"]
        L[Lee el estado] --> FS[Fail-safe] --> M[Servo + ESC + LEDs] --> T["Telemetría<br/>cada 200 ms"]
    end
    CB -->|estado compartido| L
    T -.->|esp_now_send| OUT[A la emisora]
```

### 1. El callback: cortísimo a propósito

El [callback de ESP-NOW](03-RECEPCION-ESP-NOW.md) no corre en una tarea nuestra:
corre **dentro de la tarea de Wi-Fi del sistema**. Y esa tarea es la que mantiene
viva la radio. Si el callback se pusiera a mover el servo, pintar LEDs y hacer
cuentas, estaría robándole tiempo justo a la parte que recibe los paquetes. El
resultado sería paradójico: por procesar bien un paquete, perderíamos los
siguientes.

Por eso el callback hace lo mínimo (copiar los 8 bytes, marcar la hora, apuntar el
`t_ms` y el RSSI, y salir) y le pasa el marrón a otro.

> **Este es el motivo de que la telemetría NO se mande desde el callback**, que a
> primera vista parecería el sitio natural: "me llega un paquete, contesto". Pero
> `esp_now_send` no es gratis: mete el paquete en la cola de transmisión del Wi-Fi y
> puede tardar lo suyo. Hacerlo dentro del callback significaría entretener a la tarea
> de Wi-Fi **justo en el peor momento**, cuando está atendiendo la recepción. En este
> proyecto ya pasó: bloquear el callback provoca **pérdida de paquetes en ráfagas**,
> que es exactamente el fallo más difícil de diagnosticar (va bien un rato y de golpe
> el coche da un tirón). Así que el callback solo deja los datos preparados en unas
> variables, y quien los envía es la tarea de control, con calma y a su ritmo.

### 2. La tarea de control: el músculo, a 100 Hz

Todo el trabajo de verdad vive en `control_task`, una tarea nuestra que se despierta
**100 veces por segundo** (cada 10 ms) con toda la calma del mundo:

```c
xTaskCreate(control_task, "control_task", 4096, NULL, 5, NULL);
```

En cada vuelta: mira si hay comando nuevo, comprueba el fail-safe, mueve el servo y
el ESC, actualiza los LEDs y, si toca, manda la telemetría de vuelta. Para mantener el
ritmo exacto usa `vTaskDelayUntil`, que la despierta en el instante justo sin acumular
deriva:

```c
const TickType_t periodo = pdMS_TO_TICKS(1000 / CONTROL_HZ);   // 10 ms
TickType_t ultimaHora = xTaskGetTickCount();
while (1) {
    // ...trabajo...
    vTaskDelayUntil(&ultimaHora, periodo);   // duerme hasta el próximo tick
}
```

Los 10 ms van de sobra: la emisora manda cada ~20 ms, así que revisar el doble de
rápido garantiza que ningún comando espere. Y entre vuelta y vuelta la tarea
**duerme**, dejándole el núcleo al Wi-Fi. Ese "dormir" es la clave para que un solo
núcleo dé para todo.

### Tareas rápidas y tareas lentas dentro de la misma vuelta

Fíjate en que no todo lo que hay dentro del bucle va a 100 Hz. La tarea se despierta
cada 10 ms, pero cada cosa se hace a su ritmo mirando el reloj:

| Trabajo | Cada cuánto | Cómo se controla |
|---------|-------------|------------------|
| Leer el comando y aplicarlo | cada vuelta (10 ms) | siempre |
| Comprobar el fail-safe | cada vuelta (10 ms) | siempre |
| Fase del parpadeo de LEDs | 100 ms | `INTERVALO_PARPADEO` |
| Mandar la telemetría | 200 ms | `ahora - tUltimaTelem >= 200` |

Es el patrón clásico de "un solo bucle, varios relojes", y evita tener que crear una
tarea nueva (con su pila y su cambio de contexto) para algo que se hace cinco veces
por segundo. La telemetría, además, es lo último de la vuelta: si algo va justo de
tiempo, lo importante ya se ha hecho.

## La cerradura: `portMUX` y las secciones críticas

Tenemos dos actores (el callback y la tarea de control) que tocan la **misma
variable**: el estado recibido (`estadoRx`). El callback lo escribe; la tarea lo
lee. ¿Qué pasa si la tarea intenta leer justo mientras el callback está a medias de
escribir? Podría leer un paquete "a medio hacer": el modo nuevo pero el ángulo
viejo, por ejemplo. Un desastre silencioso.

La solución es una **sección crítica** protegida con un `portMUX`, una cerradura
muy pequeña y rápida:

```c
static portMUX_TYPE rxMux = portMUX_INITIALIZER_UNLOCKED;

// El callback ESCRIBE:
portENTER_CRITICAL(&rxMux);
memcpy(&estadoRx, data, sizeof(estadoRx));
hayNuevas = true;
portEXIT_CRITICAL(&rxMux);

// La tarea de control LEE:
portENTER_CRITICAL(&rxMux);
if (hayNuevas) { estado = estadoRx; hayNuevas = false; nuevas = true; }
uint32_t ultimo = ultimoPaquete;
portEXIT_CRITICAL(&rxMux);
uint32_t ahora = millis();   // siempre DESPUÉS de copiar 'ultimo'
```

Entre `ENTER` y `EXIT`, nadie más puede tocar esa zona. Como el copiado son 8 bytes,
la cerradura se abre y se cierra en un suspiro, así que no molesta a la radio. Es la
misma técnica que usa la emisora para compartir estado entre sus tareas.

> **Una trampa que tenía este código:** `ultimoPaquete` (el reloj del fail-safe) se leía
> fuera de la sección crítica y **después** de mirar la hora. Leer un `uint32_t` es
> atómico, pero eso no bastaba: si llegaba un paquete entre las dos lecturas, saltaba
> un fail-safe falso. Lo cuenta [Fail-safe](06-FAILSAFE.md).

### Los datos de la telemetría tampoco necesitan cerradura

Las variables del canal de vuelta juegan a lo mismo:

```c
static volatile uint32_t ultimo_t_ms = 0;    // t_ms del último control recibido (el eco)
static volatile int8_t   ultimo_rssi = 0;    // RSSI del último control recibido
static volatile bool     emisora_conocida = false;
```

Las escribe el callback y las lee la tarea de control, igual que `estadoRx`... pero
aquí **no hace falta `portMUX`**, y la razón es que son
tipos de **32 y 8 bits alineados**, y en el RISC-V del C3 leerlos o escribirlos es una
sola instrucción, indivisible. No existe el "medio valor". El peor caso posible es que
la tarea lea el dato de un paquete y un microsegundo después llegue otro más nuevo, lo
cual da exactamente igual: son cifras informativas para una pantalla.

Con `estadoRx` sí hace falta la cerradura porque son **8 bytes juntos que tienen que
ser coherentes entre sí** (no quieres el modo nuevo con el ángulo viejo). Aquí, en
cambio, cada valor se sostiene solo.

El `volatile` de esas declaraciones es otra cosa distinta y también necesaria: le dice
al compilador que **puede cambiar por su cuenta**, fuera del flujo del bucle. Sin él,
el optimizador tendría toda la razón del mundo al pensar "esta variable nadie la toca
dentro del `while`, me la guardo en un registro", y la tarea se quedaría leyendo un
valor congelado para siempre.

> `emisora_mac` (6 bytes) no es `volatile` ni va protegida, y aquí el que manda es el
> orden: solo se escribe **una vez**, y `emisora_conocida` no se pone a `true` hasta
> **después** de haberla copiado. La tarea de control nunca mira la MAC sin haber visto
> antes esa bandera, así que cuando la lee ya está completa.

## `app_main` arranca todo y se aparta

Como en la emisora, aquí `app_main` no se queda en un bucle infinito estilo Arduino.
Prepara el terreno (NVS, LEDs, PWM, Wi-Fi/ESP-NOW), lanza la tarea de control y
**termina tranquilamente**. La tarea sigue corriendo por su cuenta:

```c
void app_main(void) {
    // ...nvs_flash_init(), init_leds(), init_pwm(), init_wifi_espnow()...
    ultimoPaquete = millis();   // evita disparar el fail-safe nada más arrancar
    xTaskCreate(control_task, "control_task", 4096, NULL, 5, NULL);
}
```

Fíjate en ese `ultimoPaquete = millis()` antes de crear la tarea: le da al reloj del
fail-safe un valor fresco de partida, para que el coche no crea que ya perdió la
señal en el primer milisegundo de vida.

---

« [Anterior: Fail-safe](06-FAILSAFE.md) · [📚 Índice](README.md) · [Siguiente: Entorno y puesta en marcha »](08-ENTORNO-Y-PUESTA-EN-MARCHA.md)
