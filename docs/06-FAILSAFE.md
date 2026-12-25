# 6. Fail-safe

Este es, sin discusión, el capítulo más importante por seguridad. Un coche de RC
con motor tiene que saber **qué hacer cuando se queda sin órdenes**. Y la respuesta
no puede ser "seguir con la última que recibí".

## El problema

Imagina que vas conduciendo a fondo y, de repente, se corta la señal: te alejaste
demasiado, se apagó la emisora, se agotó una batería o el mando se desconectó del
S3. ¿Qué hace el coche?

Si no hiciéramos nada, el receptor se quedaría con la **última orden congelada**. Y
si esa última orden era "acelera a tope", el coche saldría disparado sin control
hasta estamparse o quedarse sin batería. Un coche que se queda a tope porque perdió
la señal es un peligro de verdad, no un detalle menor.

## La solución: un latido y un reloj

La idea es sencilla: el receptor vigila **cuánto hace que recibió el último
paquete**. Mientras la emisora esté viva, los paquetes llegan sin parar (decenas por
segundo) y ese reloj se reinicia constantemente. En cuanto dejan de llegar, el reloj
se dispara y salta el fail-safe.

Recuerda que el [callback de ESP-NOW](03-RECEPCION-ESP-NOW.md) apuntaba la hora de
cada paquete:

```c
ultimoPaquete = millis();   // dentro del callback: "acabo de recibir algo"
```

Y la tarea de control, en cada vuelta (100 veces por segundo), comprueba si ha
pasado demasiado tiempo:

```c
if (ahora - ultimo > FAILSAFE_MS) {   // 'ultimo' = copia de ultimoPaquete
    // ...sin señal: a posición segura...
}
```

El orden importa: primero se copia `ultimoPaquete` (dentro de la sección crítica) y
**después** se mira el reloj. Al revés, un paquete que llegara justo entre medias
tendría una hora posterior a `ahora`, la resta sin signo se desbordaría y saltaría un
fail-safe falso.

`FAILSAFE_MS` está en **500 ms**. ¿Por qué medio segundo? Porque la emisora manda a
unos 50 paquetes por segundo (uno cada ~20 ms). Que pasen 500 ms sin recibir nada
significa **~25 paquetes perdidos seguidos**: eso ya no es un bache puntual de la
radio, es una pérdida real de señal. El umbral es lo bastante corto para reaccionar
rápido y lo bastante largo para no saltar por un paquete suelto que se pierda.

```mermaid
flowchart LR
    A[Llega paquete] -->|reinicia el reloj| B[ultimoPaquete = ahora]
    B --> C{¿ahora - ultimoPaquete<br/>> 500 ms?}
    C -->|No| D[Conducción normal]
    C -->|Sí| E[FAIL-SAFE]
```

## Qué hace cuando salta

Cuando el fail-safe se activa, el receptor lleva todo a un estado seguro **una sola
vez** (no lo repite en bucle) y deja de aplicar comandos:

```c
if (!enFailsafe) {
    enFailsafe = true;
    aplicar_esc(ESC_NEUTRO);        // motor parado
    aplicar_servo(estado.angulo_centro);   // ruedas rectas, según el trim de la emisora
    parpadeando = false;
    led_strip_clear(led_strip);     // luces apagadas = "sin señal"
    ESP_LOGW(TAG, "FAILSAFE: sin senal del mando -> neutro");
}
```

En resumen:

| Actuador | Estado en fail-safe |
|----------|---------------------|
| **Motor (ESC)** | Neutro (parado) |
| **Servo** | Centrado (recto) |
| **LEDs** | Apagados |

Los LEDs apagados no son solo estética: son tu **aviso visual** de que el coche se
quedó sin órdenes. Si ves el coche a oscuras, ya sabes que no te está oyendo.

> **Y en fail-safe el coche también se calla.** Cuando salta, la tarea de control da
> la vuelta al bucle sin llegar al paso de la telemetría, así que **deja de mandar el
> paquete de vuelta**. Eso tiene un efecto útil al otro lado: la emisora, al ver que
> no le llega telemetría desde hace más de un segundo, sabe que ha perdido el coche y
> apaga el icono de cobertura de su pantalla. Los dos extremos se dan cuenta de la
> caída, cada uno por su lado. Ver [Recepción ESP-NOW](03-RECEPCION-ESP-NOW.md).

## Se recupera solo

El fail-safe no es una trampa de la que haya que rescatar al coche a mano. En cuanto
vuelve a llegar un paquete, `ultimoPaquete` se actualiza, la condición deja de
cumplirse y la tarea de control retoma la conducción normal en el siguiente ciclo.
Enciendes otra vez la emisora, o vuelves al rango, y el coche revive solo.

## Por qué esto depende de la emisora

Aquí está la parte honesta del diseño: este fail-safe funciona **porque la emisora
manda un flujo constante de paquetes**, incluso cuando no tocas nada. Ese goteo
continuo es el "latido" que el coche vigila. La ausencia de latido es la señal de
alarma.

Si la emisora dejara de emitir por otro motivo que no fuera una pérdida real (por
ejemplo, si algún día se optimizara para "mandar solo cuando cambie algo"), el
receptor lo interpretaría como pérdida de señal y frenaría. Por eso el contrato
entre los dos lados es: **la emisora emite sin parar mientras esté viva**. El
receptor confía en ese latido para distinguir "todo va bien y no toco nada" de "me
he quedado solo".

> Nota de contexto: en el [otro repositorio](https://github.com/Placix5/ESP32Transmitter)
> la emisora tiene su propia red: si se desconecta el mando, sigue
> enviando pero en neutro. Este fail-safe cubre lo demás: que la emisora se apague o te
> vayas de rango.

---

« [Anterior: Los LEDs](05-LEDS.md) · [📚 Índice](README.md) · [Siguiente: FreeRTOS »](07-FREERTOS.md)
