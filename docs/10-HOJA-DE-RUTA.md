# 10. Hoja de ruta

Prefiero ser sincero con el estado del receptor. Funciona, conduce bien y para el
coche cuando debe, pero está vivo y le quedan cosas. Si te apetece colaborar,
cualquiera de estas es un buen punto de entrada.

## Lo que todavía no está pulido (y me consta)

- **El canal Wi-Fi no está fijado a mano.** Igual que en la emisora, conviene fijar
  el canal explícitamente en ambos lados. Es una causa típica de que dos placas no
  se hablen aunque el código esté bien.
- **No se comprueban los errores de arranque.** Si el LED, el PWM o la radio fallan
  al iniciarse, el programa sigue como si nada. Lo suyo sería abortar con un mensaje
  claro (varias llamadas de init devuelven un `esp_err_t` que ahora se ignora).
- **Sin cifrado ni lista de emisores permitidos.** Ahora mismo el receptor acepta
  cualquier paquete de 3 bytes que le llegue en su canal. Filtrar por la MAC del
  emisor o cifrar el enlace lo haría más robusto.
- **Sin telemetría de vuelta.** El coche solo escucha; no le devuelve nada a la
  emisora. Estaría bien mandar de vuelta batería, temperatura del ESC o intensidad
  de señal.

## Ideas para más adelante

Son cosas que me rondan, sin prisa:

- **Motor de sonido (aparcado).** Hubo un intento de darle sonido al coche por
  **I2S** (efectos de motor por un pequeño altavoz). Obligaba a un chip con más
  músculo —se llegó a probar un **ESP32-S3**— y de momento está **aparcado**, pero
  la idea sigue ahí para quien quiera retomarla.
- **Pantalla OLED de telemetría** en el propio coche o en un banco de pruebas, para
  ver modo, gas y estado de la radio de un vistazo.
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

Recuerda que este repo es solo la mitad del proyecto. La otra —el mando y la
emisora— está en [**ESP32Transmitter**](https://github.com/Placix5/ESP32Transmitter).
La gracia de esto no era solo hacer andar un coche, sino que se entienda cómo anda.

---

« [Anterior: Adaptarlo a tu coche](09-ADAPTARLO.md) · [📚 Índice](README.md) · [Volver a la portada](../README.md)
