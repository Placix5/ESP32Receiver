```
██████╗  ██╗  ██╗
██╔══██╗ ╚██╗██╔╝
██████╔╝  ╚███╔╝
██╔══██╗  ██╔██╗
██║  ██║ ██╔╝ ██╗
╚═╝  ╚═╝ ╚═╝  ╚═╝
   R E C E P T O R  ·  el lado que va en el coche
```

# 🚗 ESP32 RC Receiver · RECEPTOR (RX)

El cerebro que va **dentro del coche**. Escucha por radio las órdenes que manda la
emisora y las convierte en movimiento: gira el servo, mete gas al motor y enciende
las luces.

Este repositorio es la otra mitad del proyecto
[**ESP32Transmitter**](https://github.com/Placix5/ESP32Transmitter) (la emisora,
que lee un mando de Xbox). Aquí vive un **ESP32-C3** que recibe por **ESP-NOW** un
paquetito de 3 bytes y mueve el coche con él.

> Este repo es el **receptor**. La emisora (el mando de Xbox por USB) está en
> **[ESP32Transmitter (TX)](https://github.com/Placix5/ESP32Transmitter)**. Los dos
> tienen que estar flasheados para que el coche ande.

---

## Su papel dentro del sistema

```mermaid
flowchart LR
    A[Mando Xbox] -->|cable USB| B[ESP32-S3<br/>EMISORA]
    B -->|ESP-NOW<br/>largo alcance| C[ESP32-C3<br/>RECEPTOR<br/>este repo]
    C -->|PWM 50 Hz| D[Servo dirección<br/>MG996R]
    C -->|PWM 50 Hz| E[Variador / ESC<br/>YS-60A-RTR]
    C -->|RMT| F[3 LEDs WS2812]
```

La emisora hace todo el trabajo "listo": lee el mando, decide el modo, calcula el
gas y el giro. Al coche le llegan solo **tres números** ya masticados, y el
receptor se limita a obedecer. Por eso este lado puede ser un chip pequeño, barato
y de un solo núcleo.

---

## Qué hace

- **Recibe por ESP-NOW** un paquete de 3 bytes (`modo`, `motor`, `dirección`) que
  manda la emisora, a decenas de veces por segundo.
- **Mueve el servo de dirección y el variador (ESC)** generando dos señales **PWM
  a 50 Hz** por hardware (periférico LEDC del ESP32-C3).
- **Enciende 3 LEDs WS2812** que indican el modo (🟢 Eco, 🔵 Normal, 🔴 Sport),
  parpadean al cambiar de modo y hacen de "barra de gas" según aceleras.
- **Fail-safe de verdad:** si deja de recibir órdenes más de medio segundo, pone el
  motor en punto muerto, centra el servo y apaga las luces. Un coche que se queda a
  tope porque perdió la señal es un problema serio.
- **Migrado de Arduino a ESP-IDF nativo.** Antes usaba FastLED y ESP32Servo; ahora
  usa los periféricos nativos del chip (LEDC y RMT), que van más finos.

---

## Qué necesitas

- Una placa **ESP32-C3** (pequeña, para ir escondida en el coche).
- Un **variador / ESC** estándar de 50 Hz (aquí uso un **YS-60A-RTR**, vale
  cualquiera similar).
- Un **servo de dirección** estándar (aquí un **MG996R**).
- **3 LEDs WS2812** (tira o módulo, tipo NeoPixel).
- La **emisora** ya montada y flasheada (repositorio
  [ESP32Transmitter](https://github.com/Placix5/ESP32Transmitter)).

La lista al detalle, los pines y el aviso de alimentación están en
[**Entorno y puesta en marcha**](docs/08-ENTORNO-Y-PUESTA-EN-MARCHA.md).

---

## Empezar

```bash
git clone https://github.com/Placix5/ESP32Receiver.git
cd ESP32Receiver
idf.py set-target esp32c3
idf.py build
idf.py -p PUERTO flash monitor
```

Fíjate en el `set-target esp32c3`: **este lado es un C3**, no un S3. La dependencia
de los LEDs (`espressif/led_strip`) la descarga ESP-IDF solo, viene declarada en
`main/idf_component.yml`.

Al arrancar, el receptor imprime por el monitor su **dirección MAC**. Apúntala:
es la que hay que poner en `client_mac` de la emisora para que le hable solo a este
coche. Lo explica [**Recepción ESP-NOW**](docs/03-RECEPCION-ESP-NOW.md).

---

## 📚 Documentación

Esto no es solo para clonarlo, es para **entenderlo**. La documentación está
pensada para que aprendas los conceptos aunque no hayas tocado un microcontrolador.
Empieza por el índice:

### → [**Ir a la documentación**](docs/README.md)

Un adelanto de lo que encontrarás:

| Sección | De qué trata |
|---------|--------------|
| [Qué es el receptor](docs/01-QUE-ES-EL-RECEPTOR.md) | Su papel dentro del sistema y por qué es el lado "tonto". |
| [Arquitectura](docs/02-ARQUITECTURA.md) | El viaje del paquete a las ruedas, visto desde el C3. |
| [Recepción ESP-NOW](docs/03-RECEPCION-ESP-NOW.md) | Recibir, unicast, Long Range, el callback mínimo y la MAC. |
| [PWM: servo y ESC](docs/04-PWM-SERVO-Y-ESC.md) | LEDC, pulsos de 50 Hz, mapeos y armado del variador. |
| [Los LEDs](docs/05-LEDS.md) | led_strip por RMT, animaciones y por qué gana a FastLED aquí. |
| [Fail-safe](docs/06-FAILSAFE.md) | Por qué, cómo, y por qué necesita el flujo fijo de la emisora. |
| [FreeRTOS](docs/07-FREERTOS.md) | Un solo núcleo, callback + tarea de control y secciones críticas. |
| [Entorno y puesta en marcha](docs/08-ENTORNO-Y-PUESTA-EN-MARCHA.md) | ESP-IDF, `set-target esp32c3`, flashear y emparejar por MAC. |
| [Adaptarlo a tu coche](docs/09-ADAPTARLO.md) | Pines, rangos de pulso, brillo y calibración a tu chasis. |
| [Hoja de ruta](docs/10-HOJA-DE-RUTA.md) | Lo que falta y en qué puedes echar una mano. |

---

## Créditos y licencia

Este proyecto usa el componente oficial
[**espressif/led_strip**](https://components.espressif.com/components/espressif/led_strip)
para manejar los WS2812 por RMT. El resto es ESP-IDF puro.

El código se publica bajo licencia MIT. Úsalo, rómpelo, modifícalo y comparte lo
que aprendas.
