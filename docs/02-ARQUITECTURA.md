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
2. **El callback copia los 3 bytes y sale corriendo.** No hace cuentas ni mueve
   nada: solo guarda el paquete en una variable compartida, apunta la hora de
   llegada y termina. Cuanto menos tiempo pase aquí, mejor recibe la radio (ver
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

Todo esto ocurre en milisegundos y se repite decenas de veces por segundo, así que
la conducción se siente inmediata.

## El plano del receptor

Dos "actores" se reparten el trabajo, y esa separación es el corazón del diseño:

```mermaid
flowchart TD
    RX[Antena Wi-Fi] -->|paquete de 3 bytes| CB["callback on_data_recv()<br/>(contexto WiFi)"]
    CB -->|copia rápida bajo portMUX| EST["estado compartido<br/>estadoRx + marca de tiempo"]
    EST -->|lee cada 10 ms| CT["control_task()<br/>100 Hz"]
    CT --> FS{¿fail-safe?}
    FS -->|sin señal| SEG[Neutro + centrado + luces apagadas]
    FS -->|con señal| ACT[Servo + ESC + LEDs]
```

- El **callback** es la puerta de entrada. Vive dentro de la tarea de Wi-Fi, así
  que tiene que ser cortísimo.
- La **tarea de control** es el músculo. Es donde de verdad se mueve el coche, se
  vigila el fail-safe y se animan las luces.

Entre los dos se pasan la información por una variable compartida, protegida con una
pequeña cerradura (`portMUX`) para que no se pisen. Todo esto lo desmenuzamos en
[FreeRTOS](07-FREERTOS.md).

## El paquete: los mismos 3 bytes que manda la emisora

Para que los dos lados se entiendan, la estructura del mensaje es **idéntica** a la
de la emisora, byte por byte. En el código
([`main/main.c`](../main/main.c)) es esta:

```c
typedef struct __attribute__((packed)) MensajeRadio {
  uint8_t modo_conduccion;  // 0 = Eco, 1 = Normal, 2 = Sport
  uint8_t pwm_motor;        // valor para el variador (0-180, 90 = neutro)
  uint8_t angulo_servo;     // ángulo de la dirección (0-180, 90 = recto)
} MensajeRadio;
```

Tres números, un byte cada uno. El `__attribute__((packed))` le dice al compilador
que **no deje huecos** entre los campos: los procesadores a veces dejan espacios en
blanco para leer más rápido, pero aquí no lo queremos. El receptor tiene que sacar
exactamente los mismos 3 bytes, en el mismo orden y sin huecos, para que los
números coincidan a los dos lados de la radio. Si un lado dejara un hueco y el otro
no, el coche leería basura.

En las siguientes secciones abrimos cada tramo: primero cómo llega el paquete,
luego cómo se convierte en movimiento.

---

« [Anterior: Qué es el receptor](01-QUE-ES-EL-RECEPTOR.md) · [📚 Índice](README.md) · [Siguiente: Recepción ESP-NOW »](03-RECEPCION-ESP-NOW.md)
