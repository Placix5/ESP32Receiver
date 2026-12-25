# 9. Adaptarlo a tu coche

Ningún coche de RC es igual que otro, así que casi seguro tendrás que ajustar un
par de cosas. Como en la emisora, todo lo tocable está en forma de `#define` al
principio de [`main/main.c`](../main/main.c), para no tener que rebuscar por el
código.

## La tabla de ajustes

### Pines

| Parámetro | Qué hace | Valor por defecto |
|-----------|----------|-------------------|
| `PIN_LED` | Pin de datos de los LEDs WS2812 | `1` (GPIO1) |
| `PIN_ESC` | Pin de señal del variador | `2` (GPIO2) |
| `PIN_SERVO` | Pin de señal del servo | `3` (GPIO3) |

### Servo de dirección

| Parámetro | Qué hace | Valor por defecto |
|-----------|----------|-------------------|
| `SERVO_US_MIN` / `SERVO_US_MAX` | Ancho de pulso en los extremos (µs) | `500` / `2500` |
| `SERVO_CENTRO` | Ángulo (0–180) de "recto" **hasta que llega el primer paquete**; después manda el trim de la emisora | `85` |

### Variador (ESC)

| Parámetro | Qué hace | Valor por defecto |
|-----------|----------|-------------------|
| `ESC_US_MIN` / `ESC_US_MAX` | Ancho de pulso en los extremos (µs) | `1000` / `2000` |
| `ESC_NEUTRO` | Valor (0–180) que el emisor manda como "parado" | `90` |
| `THROTTLE_INVERTED` | Qué lado es "acelerar" para la barra de LEDs (`false` = pwm mayor que el neutro). Debe cuadrar con `MOTOR_INVERTIDO` de la emisora | `false` |

### LEDs y control

| Parámetro | Qué hace | Valor por defecto |
|-----------|----------|-------------------|
| `NUM_LEDS` | Cuántos WS2812 tienes | `3` |
| `BRILLO` | Brillo global de los LEDs (0–255) | `50` |
| `INTERVALO_PARPADEO` | Milisegundos entre fases del parpadeo | `100` |
| `CONTROL_HZ` | Frecuencia de la tarea de control | `100` |
| `FAILSAFE_MS` | Sin paquete durante este tiempo → posición segura | `500` |

> **La telemetría no tiene `#define`.** El ritmo del paquete de vuelta está escrito
> tal cual en el paso 5 de `control_task`: `ahora - tUltimaTelem >= 200`, o sea cada
> **200 ms (~5 Hz)**. Si quisieras que la emisora refrescase la cobertura más a menudo,
> ahí es donde se toca, pero no bajes mucho de ahí sin motivo: cada paquete de vuelta
> es tiempo de antena que le quitas al flujo de control de 50 Hz, que es lo que de
> verdad importa. Ver [Recepción ESP-NOW](03-RECEPCION-ESP-NOW.md).

## Problemas típicos y cómo resolverlos

- **He actualizado y ahora el coche no se mueve nada.** Lo primero que hay que
  descartar: el paquete de control ha pasado de 7 a 8 bytes, así que **hay que
  reflashear las dos placas**. Con una nueva y otra vieja, el tamaño no cuadra y los
  paquetes se descartan en silencio. Lo explica
  [Recepción ESP-NOW](03-RECEPCION-ESP-NOW.md).
- **El coche gira poco o se pasa de recorrido.** Ajusta `SERVO_US_MIN` y
  `SERVO_US_MAX`. Acércalos entre sí para un giro más suave; sepáralos para uno más
  amplio. Ve poco a poco: si te pasas, el servo forzará contra el tope físico y
  zumbará. Recuerda que el ángulo lo calcula la [emisora](https://github.com/Placix5/ESP32Transmitter)
  (manda 0–180); aquí solo defines a qué pulso corresponde cada extremo.
- **Las ruedas no quedan rectas en reposo.** Ajusta el centro desde el modo
  configuración de la emisora y guárdalo, o centra la dirección mecánicamente en el
  trapecio. Ese mismo centro es al que vuelve el [fail-safe](06-FAILSAFE.md).
  `SERVO_CENTRO` solo se usa al encender, antes del primer paquete.
- **El motor va al revés (el gas frena).** El sentido del motor se invierte en la
  **emisora** con `MOTOR_INVERTIDO`; hazlo allí. Aquí en el receptor,
  `THROTTLE_INVERTED` solo sirve para que la barra de gas de los LEDs se encienda al
  acelerar (ponlo a `true` si activaste `MOTOR_INVERTIDO`). Y revisa la calibración del ESC. Si tu variador entiende la señal al
  contrario, puede que necesites intercambiar `ESC_US_MIN` y `ESC_US_MAX` o
  recalibrar su recorrido. Repasa la [sección de PWM](04-PWM-SERVO-Y-ESC.md) si
  dudas.
- **El coche no arma / el ESC pita sin parar.** El variador necesita ver el neutro
  al encender. Comprueba que `ESC_NEUTRO` deja de verdad el motor parado; si no,
  ajústalo hasta que el ESC quede en silencio de armado.
- **Los LEDs deslumbran o van justos de brillo.** Sube o baja `BRILLO`. Y si pones
  más (o menos) de 3 LEDs, actualiza `NUM_LEDS`.
- **El fail-safe salta cuando no debe (o tarda demasiado).** Sube `FAILSAFE_MS` si
  tu radio pierde muchos paquetes en tu entorno; bájalo si quieres que el coche
  reaccione aún más rápido a la pérdida de señal. No lo pongas por debajo de unos
  pocos ciclos de la emisora o saltará por baches normales.

## Un método que funciona

Antes de salir a rodar, calibra sobre la mesa:

1. Coche **levantado**, ruedas al aire.
2. Enciende receptor y emisora. Comprueba que el centro del stick deja la dirección
   recta; si no, ajusta el centro desde la emisora.
3. Prueba los extremos de dirección y ajusta `SERVO_US_MIN`/`SERVO_US_MAX` hasta que
   el servo llegue justo a los topes **sin forzar**.
4. Prueba gas y freno con cuidado (¡ruedas al aire!). Ajusta el neutro y, si hace
   falta, recalibra el ESC.
5. Solo cuando lo tengas fino, baja el coche al suelo y empieza suave (modo Eco en
   la emisora).

Con eso tendrás el coche a tu gusto y sin sustos.

---

« [Anterior: Entorno y puesta en marcha](08-ENTORNO-Y-PUESTA-EN-MARCHA.md) · [📚 Índice](README.md) · [Siguiente: Hoja de ruta »](10-HOJA-DE-RUTA.md)
