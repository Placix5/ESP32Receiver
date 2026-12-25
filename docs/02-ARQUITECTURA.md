# 2. Arquitectura: de la antena a la rueda

En la emisora seguimos el viaje de una orden desde tu pulgar hasta que salía por la
antena. Aquí lo retomamos justo donde lo dejamos: **el paquete acaba de llegar al
coche**. Vamos a ver qué hace el C3 con él.

## El viaje, visto desde dentro del coche

Imagina que giraste el stick para torcer a la derecha. El paquete con esa orden ya
está en el aire. A partir de ahí:

1. **La antena del C3 capta el paquete.** El Wi-Fi del chip lo recibe y, como
   llevamos ESP-NOW registrado, dispara un *callback* (una función que salta sola
   cuando llega algo).
2. **El callback copia los 8 bytes y sale corriendo.** No hace cuentas ni mueve
   nada: solo guarda el paquete en una variable compartida, apunta la hora de
   llegada, se queda con la marca de tiempo del emisor y el RSSI de ese paquete, y
   termina. Cuanto menos tiempo pase aquí, mejor recibe la radio (ver
   [FreeRTOS](07-FREERTOS.md)).
3. **La tarea de control recoge el testigo.** Una tarea aparte, que se despierta
   **100 veces por segundo**, mira si hay un comando nuevo y lo procesa con calma.
4. **Comprueba el fail-safe.** ¿Cuánto hace del último paquete? Si es demasiado
   (medio segundo), no aplica nada: pone todo en seguro. Si la señal está viva,
   sigue.
5. **Traduce los números a movimiento.** El ángulo del servo y el valor del motor
   se convierten en dos pulsos PWM de 50 Hz (ver [PWM](04-PWM-SERVO-Y-ESC.md)).
6. **El servo gira y el ESC mete la potencia que toca.** La rueda tuerce a la
   derecha. Fin del viaje.
7. **De paso, actualiza los LEDs** según el modo y cuánto estás acelerando (ver
   [LEDs](05-LEDS.md)).
8. **Y de vez en cuando, contesta.** Cada 200 ms esa misma tarea manda un paquete de
   vuelta a la emisora con el eco de su marca de tiempo y el RSSI que ve el coche.
   No forma parte del viaje de la orden: es un aparte que va a su ritmo.

Todo esto ocurre en milisegundos y se repite decenas de veces por segundo, así que
la conducción se siente inmediata.

## El camino de vuelta

Hasta hace poco esto era una calle de un solo sentido: la emisora hablaba y el coche
obedecía sin decir ni mu. Ahora hay **canal de vuelta**, y sirve para algo muy
concreto: que la emisora sepa **cómo de bien va el enlace**.

El truco es más simple de lo que parece. La emisora mete en cada paquete de control
un `t_ms`, que es su propio reloj en el instante de enviar. El coche **no lo usa para
nada**: se lo guarda y lo devuelve tal cual en el paquete de telemetría. Cuando le
llega de vuelta, la emisora hace una resta (su reloj de ahora menos el eco) y ya
tiene la **latencia ida y vuelta (RTT)**, medida con un solo reloj y sin necesidad de
sincronizar nada entre las dos placas.

De propina, el coche añade el **RSSI** (la fuerza de señal en dBm) con la que le
llegan los paquetes de control. Con esas dos cifras la emisora pinta en su OLED el
icono de cobertura y el `PING: xx MS`. El detalle de cómo se hace está en
[Recepción ESP-NOW](03-RECEPCION-ESP-NOW.md).

## El plano del receptor

Dos "actores" se reparten el trabajo, y esa separación es el corazón del diseño:

```mermaid
flowchart TD
    RX[Antena Wi-Fi] -->|paquete de 8 bytes| CB["callback on_data_recv()<br/>(contexto WiFi)"]
    CB -->|copia rápida bajo portMUX| EST["estado compartido<br/>estadoRx + marca de tiempo"]
    CB -->|"guarda t_ms, RSSI y la MAC del emisor"| TEL["ultimo_t_ms<br/>ultimo_rssi<br/>emisora_mac"]
    EST -->|lee cada 10 ms| CT["control_task()<br/>100 Hz"]
    CT --> FS{¿fail-safe?}
    FS -->|sin señal| SEG[Neutro + centrado + luces apagadas]
    FS -->|con señal| ACT[Servo + ESC + LEDs]
    TEL -.-> TX["esp_now_send() cada 200 ms<br/>Telemetría -> emisora"]
    CT -.-> TX
```

- El **callback** es la puerta de entrada. Vive dentro de la tarea de Wi-Fi, así
  que tiene que ser cortísimo.
- La **tarea de control** es el músculo. Es donde de verdad se mueve el coche, se
  vigila el fail-safe, se animan las luces y, por último, se manda
  la telemetría de vuelta. Ojo a ese detalle: el paquete de vuelta lo envía **la
  tarea, no el callback**. El motivo lo explicamos en [FreeRTOS](07-FREERTOS.md).

Entre los dos se pasan la información por una variable compartida, protegida con una
pequeña cerradura (`portMUX`) para que no se pisen. Todo esto lo desmenuzamos en
[FreeRTOS](07-FREERTOS.md).

## Los dos paquetes

Para que los dos lados se entiendan, las estructuras son **idénticas** a las de la
emisora, byte por byte. En el código ([`main/main.c`](../main/main.c)) son estas dos.

### De ida (emisora → coche): 8 bytes

```c
typedef struct __attribute__((packed)) MensajeRadio {
  uint8_t  modo_conduccion;  // 0 = Eco, 1 = Normal, 2 = Sport
  uint8_t  pwm_motor;        // valor para el variador (0-180, 90 = neutro)
  uint8_t  angulo_servo;     // ángulo de la dirección (0-180)
  uint8_t  angulo_centro;    // "recto" según el trim de la emisora (para el fail-safe)
  uint32_t t_ms;             // marca de tiempo del emisor (millis() al enviar)
} MensajeRadio;
```

Los tres números de siempre, un byte cada uno, el **centro de la dirección** (el que ha
hecho crecer el paquete de 7 a 8 bytes: es a donde van las ruedas en fail-safe) y los
**4 bytes del `t_ms`**, que el receptor no mira: los guarda para devolverlos.

### De vuelta (coche → emisora): 5 bytes

```c
typedef struct __attribute__((packed)) Telemetria {
  uint32_t t_ms_eco;         // eco del t_ms del último control recibido -> RTT
  int8_t   rssi_coche;       // RSSI (dBm) que ve el coche
} Telemetria;
```

Diminuto, y sale solo **5 veces por segundo** frente a las 50 del control. Ese caudal
es tan pequeño que **no estorba** al flujo de órdenes: el enlace sigue sintiéndose
igual de vivo. Fíjate en que el RSSI es `int8_t` (con signo): los dBm de una señal de
radio son siempre negativos, del orden de -40 (pegado) a -100 (al borde del alcance).

### Por qué `packed` y por qué importa el tamaño

El `__attribute__((packed))` le dice al compilador que **no deje huecos** entre los
campos: los procesadores a veces dejan espacios en blanco para alinear los datos y
leer más rápido, pero aquí no lo queremos: a los dos lados de la radio podría no
coincidir. Cada extremo tiene que sacar exactamente los mismos bytes, en el
mismo orden y sin huecos.

> ⚠️ **Al cambiar el paquete hay que reflashear las DOS placas.** Cada lado
> comprueba el tamaño de lo que le llega (`len == sizeof(...)`) y descarta lo que no
> cuadre. Si dejas la emisora con la versión vieja de 7 bytes y el receptor con la
> nueva de 8, el coche **tirará todos los paquetes a la basura** y no se moverá ni un
> milímetro: ni error, ni aviso, solo un coche mudo con el fail-safe puesto.

En las siguientes secciones abrimos cada tramo: primero cómo llega el paquete (y cómo
se contesta), luego cómo se convierte en movimiento.

---

« [Anterior: Qué es el receptor](01-QUE-ES-EL-RECEPTOR.md) · [📚 Índice](README.md) · [Siguiente: Recepción ESP-NOW »](03-RECEPCION-ESP-NOW.md)
