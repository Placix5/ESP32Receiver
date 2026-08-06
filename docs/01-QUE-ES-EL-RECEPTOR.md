# 1. Qué es el receptor

El receptor es el **ESP32 que va dentro del coche**. Mientras tú tienes la emisora
en la mano (un ESP32-S3 con el mando de Xbox enchufado), el coche lleva escondido
un **ESP32-C3** que escucha por radio y obedece.

Si vienes del [otro repositorio](https://github.com/Placix5/ESP32Transmitter), esto
es lo que allí se llamaba "el otro lado de la radio". Aquí lo vamos a ver por
dentro.

## Un chip pequeño para un trabajo concreto

El receptor usa un **ESP32-C3**, y no es casualidad. A diferencia del S3 de la
emisora, el C3:

- Tiene **un solo núcleo** (un procesador RISC-V, no los dos de Xtensa del S3).
- Es **más pequeño, más barato y consume menos**.
- No necesita hacer de USB Host ni nada exótico: solo escuchar la radio y mover un
  par de salidas.

Para lo que tiene que hacer, va sobradísimo. Y como va a vivir metido en un chasis,
cuanto menos ocupe y menos batería gaste, mejor.

## Es el lado "tonto" a propósito

Aquí está la clave del diseño: **toda la inteligencia vive en la emisora**. Es la
emisora quien lee el mando, interpreta los gatillos, decide en qué modo estás y
calcula cuánto gas y cuánto giro toca. Al coche le llegan **tres números ya
hechos** y él se limita a aplicarlos.

```mermaid
flowchart LR
    subgraph EMISORA["EMISORA · ESP32-S3 · piensa"]
        A[Lee el mando] --> B[Decide modo] --> C[Calcula gas y giro]
    end
    subgraph RECEPTOR["RECEPTOR · ESP32-C3 · obedece"]
        D[Recibe 3 números] --> E[Mueve servo y ESC] --> F[Enciende LEDs]
    end
    C -->|"ESP-NOW · 50 Hz"| D
    D -.->|"telemetría · 5 Hz"| C
```

Ese reparto sigue igual con el canal de vuelta: el coche **informa**, pero no decide.
Manda el eco de una marca de tiempo y el RSSI que está viendo, y es la emisora la
que hace la cuenta de la latencia y lo pinta en su pantalla. Lo cuenta
[Recepción ESP-NOW](03-RECEPCION-ESP-NOW.md).

¿Por qué partirlo así? Porque **cuanto menos tenga que pensar el coche, menos cosas
pueden fallar dentro de él**. Si algún día quieres cambiar cómo se conduce (otra
curva de gas, otros modos), tocas la emisora y el coche ni se entera. El receptor
es estable y aburrido, que es justo lo que quieres del aparato que gobierna un
motor.

## Lo que sí es responsabilidad del coche

Hay una cosa que **no** puede delegar en la emisora: su propia seguridad. Si se
corta la señal (te alejas, se apaga el mando, se agota una batería), el coche no
puede quedarse con la última orden congelada. Por eso el receptor lleva su propio
**fail-safe**: si deja de oír a la emisora, para el motor él solo. Lo vemos en
detalle en [Fail-safe](06-FAILSAFE.md).

## De qué está hecho por dentro

Aunque es sencillo, el receptor toca varios periféricos del C3. Este es el mapa de
lo que vas a encontrar en el resto de la documentación:

| Pieza | Para qué | Dónde |
|-------|----------|-------|
| **ESP-NOW** | Recibir los 7 bytes de la emisora y devolverle telemetría | [cap. 3](03-RECEPCION-ESP-NOW.md) |
| **LEDC (PWM)** | Generar los pulsos del servo y el ESC | [cap. 4](04-PWM-SERVO-Y-ESC.md) |
| **led_strip / RMT** | Manejar los 3 LEDs WS2812 | [cap. 5](05-LEDS.md) |
| **Fail-safe** | Parar el coche si se pierde la señal | [cap. 6](06-FAILSAFE.md) |
| **FreeRTOS** | Repartir el trabajo (callback + tarea) | [cap. 7](07-FREERTOS.md) |

En la siguiente sección seguimos una orden completa, desde que entra por la antena
hasta que la rueda se mueve.

---

« [📚 Índice](README.md) · [Siguiente: Arquitectura »](02-ARQUITECTURA.md)
