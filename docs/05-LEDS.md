# 5. Los LEDs

El coche lleva **3 LEDs WS2812** (los típicos NeoPixel: cada uno lleva su chip y se
controlan los tres con un solo cable de datos, en el **GPIO1**). No son solo
decoración: te dicen de un vistazo en qué modo vas y cuánto estás acelerando.

## Qué muestran

```mermaid
flowchart TD
    A[Cambias de modo] --> B[Parpadeo del color del modo<br/>6 fases]
    B --> C[Barra de gas<br/>se encienden según aceleras]
    D[Sin señal / fail-safe] --> E[Todo apagado]
```

- **Color según el modo:** 🟢 verde = Eco (0), 🔵 azul = Normal (1), 🔴 rojo =
  Sport (2). Es el mismo código de colores que el LED de la emisora.
- **Parpadeo al cambiar de modo:** cuando cambias de modo, los tres LEDs parpadean
  unas cuantas veces en el nuevo color, como acuse de recibo visual.
- **Barra de gas:** cuando conduces normal, los LEDs hacen de barra: cuanto más
  aceleras, más se encienden (0, 1, 2 o los 3).
- **Apagados = sin señal:** si salta el [fail-safe](06-FAILSAFE.md), se apagan del
  todo. Coche oscuro = coche sin órdenes.

## Por qué RMT y no FastLED (la parte interesante)

En la versión Arduino, estos LEDs se manejaban con **FastLED**. Aquí se ha cambiado
al componente nativo **`led_strip`**, que por debajo usa el periférico **RMT** del
ESP32. Y no es un capricho: en este chip concreto, es una mejora técnica de
verdad.

Los WS2812 son muy exigentes con los tiempos: cada bit se codifica con pulsos de
apenas cientos de nanosegundos, y si te desvías un pelo, el LED lee un color
equivocado. Hay dos formas de generar esa señal tan fina:

| | FastLED (bit-bang) | led_strip + RMT |
|---|---|---|
| Quién genera la señal | El **procesador**, dando pulsos a mano | El **hardware RMT**, solo |
| ¿Desactiva interrupciones? | **Sí**, para que nada le estropee los tiempos | **No** hace falta |
| Efecto en el Wi-Fi | Puede **perder paquetes** mientras pinta | La radio sigue a lo suyo |

El problema del *bit-bang* (FastLED dando los pulsos a mano) es que, para clavar los
tiempos, **tiene que desactivar las interrupciones** mientras escribe en la tira. Y
en un ESP32-C3, que tiene **un solo núcleo**, ese mismo núcleo es el que también
atiende el Wi-Fi. Resultado: cada vez que se refrescan los LEDs, la radio se queda
sorda un instante y puede **perder paquetes**.

Con **RMT** eso no pasa. El hardware RMT genera la señal de los WS2812 por su
cuenta, sin que el procesador tenga que desactivar nada. El núcleo queda libre para
seguir atendiendo la radio, así que **refrescar los LEDs ya no te cuesta paquetes**.
En un chip de un solo núcleo que a la vez recibe por Wi-Fi y pinta LEDs, esa
diferencia se nota en la fiabilidad.

Arrancarlo es tan simple como esto:

```c
led_strip_config_t strip_config = { .strip_gpio_num = PIN_LED, .max_leds = NUM_LEDS };
led_strip_rmt_config_t rmt_config = { .resolution_hz = 10 * 1000 * 1000 };
led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip);
```

> El componente `espressif/led_strip` viene declarado en `main/idf_component.yml`,
> así que ESP-IDF lo descarga solo la primera vez que compilas. No tienes que hacer
> nada.

## El brillo, a mano

Los WS2812 pueden ser cegadores. Para bajarles el brillo, el código escala cada
color por un valor `BRILLO` (0–255) antes de mandarlo:

```c
static inline uint8_t con_brillo(uint8_t v) {
    return (uint8_t)((int)v * BRILLO / 255);
}
```

Por defecto está en `50` (suave, cómodo de ver sin deslumbrar). Súbelo o bájalo a
tu gusto en [Adaptarlo a tu coche](09-ADAPTARLO.md).

## Cómo se animan sin bloquear

Un detalle bonito de la implementación: la animación **no usa pausas** (`delay`).
Todo se lleva mirando el reloj dentro de la tarea de control, que corre a 100 Hz.
Por ejemplo, el parpadeo del cambio de modo cuenta 6 fases (encendido/apagado) y va
avanzando de una en una cada cierto intervalo, sin detener el resto del programa:

```c
if (parpadeando) {
    if (ahora - tUltimoCambio >= INTERVALO_PARPADEO) {
        // ...pasa a la siguiente fase del parpadeo...
        if (contadorFases >= 6) parpadeando = false;   // terminado: volvemos a la barra de gas
    }
}
```

Y para no malgastar tiempo, **solo refresca la tira cuando el dibujo cambia** (por
ejemplo, cuando la barra de gas pasa de 1 a 2 LEDs). Si nada ha cambiado desde el
ciclo anterior, no toca los LEDs. Así el coche dedica su único núcleo a lo que
importa: escuchar la radio y mover el motor.

---

« [Anterior: PWM: servo y ESC](04-PWM-SERVO-Y-ESC.md) · [📚 Índice](README.md) · [Siguiente: Fail-safe »](06-FAILSAFE.md)
