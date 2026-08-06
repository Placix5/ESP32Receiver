# 10. Hoja de ruta

Prefiero ser sincero con el estado del receptor. Funciona, conduce bien y para el
coche cuando debe, pero está vivo y le quedan cosas. Si te apetece colaborar,
cualquiera de estas es un buen punto de entrada.

## ✅ Ya hecho: telemetría bidireccional

Esto estaba en esta misma lista como pendiente y **ya está en marcha**. El coche ya no
solo escucha: cada 200 ms le devuelve a la emisora el **eco de su marca de tiempo**
(con el que ella calcula la latencia ida y vuelta) y el **RSSI en dBm** que está
viendo. La emisora lo muestra en su OLED como icono de cobertura y `PING: xx MS`.

De paso quedó resuelto lo de a quién responder: el receptor **aprende la MAC de la
emisora** del propio paquete recibido, así que no hay ninguna dirección que configurar
en este lado. Todo el detalle está en
[Recepción ESP-NOW](03-RECEPCION-ESP-NOW.md).

> Recuerda que este cambio hizo crecer el paquete de control de 3 a 7 bytes, así que
> **las dos placas tienen que ir flasheadas con la versión nueva**.

## Lo que todavía no está pulido (y me consta)

- **El coche no dice cuánta batería le queda.** Es el siguiente paso natural, y
  además ahora es fácil: **el paquete de vuelta ya existe**, solo hay que añadirle un
  campo. Lo que falta es el hardware, que es de lo más sencillo que hay: un **divisor
  de tensión** con dos resistencias desde el positivo del pack hasta un **pin ADC** del
  C3 (de ADC1, por ejemplo **GPIO0** o **GPIO4**), y masa común. El divisor es
  imprescindible: un pack de 2S da unos 8,4 V y el ADC del C3 no admite más de unos
  3,3 V, así que hay que **escalar la tensión** antes de meterla en el pin. Con eso, la
  emisora podría mostrar voltios o porcentaje y, lo importante, **avisar de batería
  baja antes de que el coche se pare solo en medio del jardín**.
- **El canal Wi-Fi no está fijado a mano.** Igual que en la emisora, conviene fijar
  el canal explícitamente en ambos lados. Es una causa típica de que dos placas no
  se hablen aunque el código esté bien. (El peer de la telemetría se añade con
  `channel = 0`, "el canal actual", precisamente para no pelearse con esto.)
- **No se comprueban los errores de arranque.** Si el LED, el PWM o la radio fallan
  al iniciarse, el programa sigue como si nada. Lo suyo sería abortar con un mensaje
  claro (varias llamadas de init devuelven un `esp_err_t` que ahora se ignora).
- **Sin cifrado ni lista de emisores permitidos.** Ahora mismo el receptor acepta
  cualquier paquete de 7 bytes que le llegue en su canal, y le contesta a quien sea.
  Filtrar por la MAC del emisor o cifrar el enlace (el peer se añade con
  `encrypt = false`) lo haría más robusto.
- **Ni temperatura del ESC ni corriente.** Con el canal de vuelta ya montado, meter
  más sensores es sobre todo cuestión de añadir campos a la `Telemetria`.

## Ideas para más adelante

Son cosas que me rondan, sin prisa:

- **Motor de sonido (aparcado).** Hubo un intento de darle sonido al coche por
  **I2S** (efectos de motor por un pequeño altavoz). Obligaba a un chip con más
  músculo (se llegó a probar un **ESP32-S3**) y de momento está **aparcado**, pero
  la idea sigue ahí para quien quiera retomarla.
- **Registro de la telemetría** para mirarlo después: guardar el histórico de RSSI y
  latencia (en la emisora, o volcándolo por el monitor) y ver de un vistazo dónde
  flojea la cobertura de tu circuito. La pantalla de la emisora ya enseña el dato en
  vivo, pero no guarda nada.
- **Curva de aceleración no lineal**, para tener más control en lo bajo (esto
  seguramente viva mejor en la emisora, que es quien calcula el gas).
- **Luces más ricas:** freno, intermitentes, marcha atrás... aprovechando que los
  WS2812 dan para mucho.
- **Una placa a medida o una carcasa impresa en 3D** para integrar el C3, el ESC y
  el servo con menos cables sueltos.

## Cómo ayudar

Si has llegado hasta aquí, ya sabes cómo funciona el coche por dentro. Cualquier
idea, corrección o *pull request* es bienvenida. Y si lo montas y te funciona (o
no), cuéntamelo por los *issues*: saber que alguien más lo ha probado ya es de
ayuda.

Recuerda que este repo es solo la mitad del proyecto. La otra (el mando y la
emisora) está en [**ESP32Transmitter**](https://github.com/Placix5/ESP32Transmitter).
La gracia de esto no era solo hacer andar un coche, sino que se entienda cómo anda.

---

« [Anterior: Adaptarlo a tu coche](09-ADAPTARLO.md) · [📚 Índice](README.md) · [Volver a la portada](../README.md)
