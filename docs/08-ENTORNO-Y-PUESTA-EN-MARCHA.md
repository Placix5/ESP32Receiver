# 8. Entorno y puesta en marcha

Aquí juntamos todo lo práctico: qué hardware necesitas, cómo dejar ESP-IDF listo,
cómo compilar y flashear el receptor y, sobre todo, cómo **emparejar las dos placas**
para que se hablen.

## Lo que necesitas tener a mano (hardware)

| Pieza | Ejemplo / nota |
|-------|----------------|
| Placa ESP32-**C3** | Pequeña y barata, va dentro del coche. **Tiene que ser un C3** (o ajustar el target). |
| Variador (ESC) | **YS-60A-RTR**, o cualquier ESC estándar de 50 Hz. |
| Servo de dirección | **MG996R**, o cualquier servo estándar de 50 Hz. |
| 3 LEDs WS2812 | Tira o módulo tipo NeoPixel, con su cable de datos. |
| Coche RC | El chasis que ya tengas. |
| La **emisora** | El ESP32-S3 del [otro repo](https://github.com/Placix5/ESP32Transmitter), ya montado. |

### Cómo se conecta al C3

Estos son los pines que usa el código (todos configurables, ver
[Adaptarlo a tu coche](09-ADAPTARLO.md)):

| Señal | Pin del C3 |
|-------|-----------|
| Datos de los LEDs WS2812 | **GPIO1** |
| Señal del ESC (variador) | **GPIO2** |
| Señal del servo | **GPIO3** |

> **Aviso importante de alimentación:** el servo se alimenta desde la salida del
> variador (el **BEC** del ESC), **nunca** desde el pin de 5 V del ESP32-C3. Un
> servo como el MG996R pide mucha corriente en los picos y te reiniciaría la placa.
> El C3 solo aporta la **señal** (el cable de datos); la fuerza la pone el ESC.
> Acuérdate también de unir las **masas (GND)** de ESC, servo, LEDs y C3.

## El entorno: ESP-IDF

Este proyecto está hecho con **ESP-IDF**, el kit de desarrollo oficial de Espressif.
No es Arduino: es la herramienta "seria" con la que Espressif espera que programes
sus chips, y la que da acceso a los periféricos nativos (LEDC, RMT, ESP-NOW) que usa
el receptor.

La forma más cómoda de instalarlo es a través de la **extensión de ESP-IDF para
Visual Studio Code**, que te pone botones para compilar, flashear y ver los mensajes
sin escribir un comando, y que además descarga todo ESP-IDF por ti.

El proceso es idéntico al de la emisora, así que no lo repetimos entero. En resumen:

1. Instala **Visual Studio Code**.
2. Instala la extensión **ESP-IDF** (la de **Espressif Systems**).
3. Paleta de comandos (`Ctrl+Shift+P`) → **`ESP-IDF: Configure ESP-IDF Extension`**
   → opción **EXPRESS** → una versión **5.x** reciente.
4. Comprueba con **`ESP-IDF: Doctor Command`**.

> **Consejo que ahorra dolores de cabeza:** instala ESP-IDF en una ruta **corta y
> sin espacios, tildes ni ñ** (por ejemplo `C:\esp` en Windows). Es la causa número
> uno de fallos raros de compilación.

Si quieres la guía paso a paso con capturas conceptuales, la tienes en la sección
equivalente del [repositorio de la emisora](https://github.com/Placix5/ESP32Transmitter).

## Compilar y flashear el receptor

Con el entorno listo, lo importante es **elegir el chip correcto**: este lado es un
**C3**, no un S3.

### Con los botones de VSCode

1. **El chip.** Icono del chip en la barra azul de abajo (o
   **`ESP-IDF: Set Espressif Device Target`**) → elige **`esp32c3`**.
2. **El puerto.** Enchufa el C3 por USB → icono del enchufe (o
   **`ESP-IDF: Select Port to Use`**) → elige el puerto (`COM…` en Windows,
   `/dev/ttyUSB0` o `/dev/ttyACM0` en Linux).
3. **Todo de un tirón.** Botón **🔥 (la llama)** →
   **`ESP-IDF: Build, Flash and Start a Monitor on Your Device`**. Compila, graba y
   abre el monitor.

### Por línea de comandos

```bash
git clone https://github.com/Placix5/ESP32Receiver.git
cd ESP32Receiver
idf.py set-target esp32c3
idf.py build
idf.py -p PUERTO flash monitor
```

Sustituye `PUERTO` por tu puerto serie. Sal del monitor con `Ctrl+]`.

> La dependencia de los LEDs (`espressif/led_strip`) la descarga ESP-IDF sola la
> primera vez, porque está declarada en `main/idf_component.yml`. No hay que hacer
> nada. La primera compilación tarda un buen rato; las siguientes vuelan.

## Emparejar las dos placas (la MAC y el Long Range)

Este es el paso que más despista si vienes solo de la emisora. Para que el coche
obedezca, las dos placas tienen que cuadrar en **dos cosas**:

> ⚠️ **Antes de nada: flashea las DOS placas con la versión actual.** El paquete de
> control ha crecido de 7 a 8 bytes (lleva ahora el centro de la dirección, para el
> fail-safe). Cada extremo descarta lo que no mida lo que espera, así que una placa
> nueva con otra vieja **no se entienden**: el coche se queda quieto y a oscuras sin
> dar ningún error. Lo cuenta [Recepción ESP-NOW](03-RECEPCION-ESP-NOW.md).

### 1. La MAC del receptor va en la emisora

Nada más flashear el receptor, mira el monitor. Verás una línea así:

```
I (…) receptor: MAC WiFi STA (esta es la que va en client_mac del emisor): 3C:84:27:AB:CD:EF
```

Copia esa MAC y ponla en la variable `client_mac` del código de la **emisora**;
luego reflashea la emisora. Con eso, la emisora le hablará directamente a tu coche.
Todo esto se explica en [Recepción ESP-NOW](03-RECEPCION-ESP-NOW.md).

> **Y solo en esa dirección.** Para la telemetría de vuelta no hay nada que
> configurar: el receptor **aprende la MAC de la emisora** del propio paquete que
> recibe. Una MAC a mano, y solo una.

### 2. El Long Range tiene que coincidir

El receptor arranca en modo **Long Range** (`WIFI_PROTOCOL_LR`). La emisora **tiene
que estar en el mismo modo**. Si un lado lo lleva y el otro no, **no se hablan**,
por muy bien que esté todo lo demás. Es la causa número uno de "las dos placas
encendidas y ni se enteran".

```mermaid
flowchart TD
    A[Flashea el receptor C3] --> B[Lee su MAC en el monitor]
    B --> C[Pon la MAC en client_mac de la emisora]
    C --> D[Asegura que ambos van en Long Range]
    D --> E[Flashea la emisora S3]
    E --> F[Enciende los dos: ya se hablan]
```

## Primer arranque: comprobaciones

1. **Coche levantado**, con las ruedas al aire. Ahórrate los sustos.
2. Enciende el receptor y mira el monitor: debe imprimir su MAC y el mensaje
   `Receptor ESP-NOW (ESP-IDF) listo. A la espera de instrucciones...`.
3. Con la emisora apagada, los LEDs del coche estarán **apagados** (fail-safe: no
   hay señal). Es lo correcto.
4. Enciende la emisora. En cuanto lleguen paquetes, los LEDs se encienden en el
   color del modo y el servo responde al mando. Ya conduces.
5. **Mira la pantalla de la emisora.** Si ves el icono de cobertura con barras, los
   dBm y un `PING: xx MS` con un número razonable (unos pocos milisegundos), es que el
   **canal de vuelta también funciona**: el coche está contestando. Es la
   comprobación más rápida de que el enlace está sano en los dos sentidos.

> Si el coche no reacciona: repasa que ambas placas estén flasheadas con la versión
> nueva (el paquete de 8 bytes), la MAC (paso 1), el Long Range (paso 2) y que las
> masas estén unidas. Casi siempre es una de esas cuatro.

> Si el coche **sí** obedece pero la emisora no muestra cobertura ni ping, entonces lo
> que falla es solo el camino de vuelta: mira que la emisora tenga registrado su
> callback de recepción y que las dos `Telemetria` midan lo mismo a los dos lados.

---

« [Anterior: FreeRTOS](07-FREERTOS.md) · [📚 Índice](README.md) · [Siguiente: Adaptarlo a tu coche »](09-ADAPTARLO.md)
