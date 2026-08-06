# Documentación del receptor

Bienvenido a la parte que de verdad importa: **entender cómo funciona el coche por
dentro**.

No hace falta que sepas programar ni que hayas tocado un microcontrolador antes.
Cada sección está pensada para leerse sola, poco a poco, con analogías y ejemplos.
Si las lees en orden, al terminar entenderás cada pieza del receptor: qué recibe,
cómo mueve el servo y el motor, por qué los LEDs se manejan como se manejan y qué
pasa cuando se corta la señal.

> Este es el lado **receptor** (el ESP32-C3 del coche). El lado **emisor** (el
> mando de Xbox) vive en el repositorio
> [ESP32Transmitter](https://github.com/Placix5/ESP32Transmitter). Cuando algo se
> entiende mejor mirando el otro lado, encontrarás un enlace.

## Cómo leer esto

Puedes ir en orden como si fuera un pequeño libro, o saltar directo a lo que te
interese. Cada página tiene al pie una navegación para moverte.

### Los cimientos
1. [**Qué es el receptor**](01-QUE-ES-EL-RECEPTOR.md) — su papel dentro del
   sistema y por qué es, a propósito, el lado sencillo.
2. [**Arquitectura**](02-ARQUITECTURA.md) — el viaje de una orden desde que entra
   por la antena hasta que mueve la rueda, y el paquete que el coche devuelve.

### La conversación
3. [**Recepción ESP-NOW**](03-RECEPCION-ESP-NOW.md) — recibir sin conexión, unicast
   por MAC, Long Range, sin power save, el callback mínimo y la **telemetría de
   vuelta** (eco de tiempo + RSSI) que hace que el enlace sea bidireccional.

### Mover el coche
4. [**PWM: servo y ESC**](04-PWM-SERVO-Y-ESC.md) — cómo el periférico LEDC convierte
   un número en pulsos de 50 Hz para el servo y el variador.
5. [**Los LEDs**](05-LEDS.md) — los WS2812 por RMT, las animaciones y por qué esto
   gana a FastLED en un chip de un solo núcleo.

### Seguridad y sistema
6. [**Fail-safe**](06-FAILSAFE.md) — la red de seguridad que para el coche si se
   pierde la señal, y por qué depende del flujo constante de la emisora.
7. [**FreeRTOS**](07-FREERTOS.md) — un solo núcleo, la tarea de control a 100 Hz,
   por qué el callback tiene que ser cortísimo y por qué la telemetría se manda
   desde la tarea y no desde él.

### La práctica
8. [**Entorno y puesta en marcha**](08-ENTORNO-Y-PUESTA-EN-MARCHA.md) — instalar
   ESP-IDF, compilar para el C3, flashear y emparejar las dos placas por MAC.
9. [**Adaptarlo a tu coche**](09-ADAPTARLO.md) — pines, rangos de pulso, brillo y
   calibración para tu chasis.
10. [**Hoja de ruta**](10-HOJA-DE-RUTA.md) — lo que falta (la batería del coche es
    el siguiente paso), el motor de sonido aparcado y en qué puedes echar una mano.

---

« [Volver a la portada](../README.md) · [Empezar: Qué es el receptor »](01-QUE-ES-EL-RECEPTOR.md)
