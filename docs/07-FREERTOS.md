# 7. FreeRTOS: un solo núcleo, dos trabajos

Por debajo de nuestro código, en el ESP32-C3 corre **FreeRTOS**, un sistema
operativo minúsculo pensado para tiempo real. Nos deja repartir el trabajo en
"tareas" que conviven. Pero aquí hay una diferencia importante con la emisora: **el
C3 tiene un solo núcleo**.

## Un núcleo para todo

El ESP32-S3 de la emisora tenía dos núcleos y podía clavar el USB en uno y dejar el
otro libre. El C3 no: tiene **un único procesador RISC-V** que lo hace *todo*
—atender el Wi-Fi, mover el servo, pintar los LEDs— turnándose muy rápido.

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
        L[Lee el estado] --> FS[Fail-safe] --> M[Servo + ESC + LEDs]
    end
    CB -->|estado compartido| L
```

### 1. El callback: cortísimo a propósito

El [callback de ESP-NOW](03-RECEPCION-ESP-NOW.md) no corre en una tarea nuestra:
corre **dentro de la tarea de Wi-Fi del sistema**. Y esa tarea es la que mantiene
viva la radio. Si el callback se pusiera a mover el servo, pintar LEDs y hacer
cuentas, estaría robándole tiempo justo a la parte que recibe los paquetes. El
resultado sería paradójico: por procesar bien un paquete, perderíamos los
siguientes.

Por eso el callback hace lo mínimo —copiar los 3 bytes, marcar la hora y salir— y le
pasa el marrón a otro.

### 2. La tarea de control: el músculo, a 100 Hz

Todo el trabajo de verdad vive en `control_task`, una tarea nuestra que se despierta
**100 veces por segundo** (cada 10 ms) con toda la calma del mundo:

```c
xTaskCreate(control_task, "control_task", 4096, NULL, 5, NULL);
```

En cada vuelta: mira si hay comando nuevo, comprueba el fail-safe, mueve el servo y
el ESC, y actualiza los LEDs. Para mantener el ritmo exacto usa `vTaskDelayUntil`,
que la despierta en el instante justo sin acumular deriva:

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
portEXIT_CRITICAL(&rxMux);
```

Entre `ENTER` y `EXIT`, nadie más puede tocar esa zona. Como el copiado son 3 bytes,
la cerradura se abre y se cierra en un suspiro, así que no molesta a la radio. Es la
misma técnica que usa la emisora para compartir estado entre sus tareas.

> **Truco de bajo nivel:** hay una variable, `ultimoPaquete` (el reloj del
> fail-safe), que la tarea de control lee **fuera** de la sección crítica. Se puede
> hacer porque es un `uint32_t` alineado, y en este chip leer o escribir esos 4
> bytes es una operación **atómica** (indivisible): nunca la pillas a medias. Para
> algo tan simple, la cerradura sobra.

## `app_main` arranca todo y se aparta

Como en la emisora, aquí `app_main` no se queda en un bucle infinito estilo Arduino.
Prepara el terreno —NVS, LEDs, PWM, Wi-Fi/ESP-NOW—, lanza la tarea de control y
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
