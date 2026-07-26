# 4. PWM: mover el servo y el ESC

Aquí es donde los tres numeritos que llegan por radio se convierten por fin en
movimiento. El servo gira, el motor mete gas, y todo gracias al mismo idioma:
**PWM**.

## Qué es PWM (recordatorio)

PWM significa *Pulse Width Modulation*, modulación por ancho de pulso. La idea es
sencilla: **encender y apagar un pin muy rápido** y jugar con *cuánto tiempo* está
encendido en cada ciclo. En radiocontrol, servos y variadores esperan una señal
muy concreta:

- Un pulso **50 veces por segundo** (50 Hz), o sea un ciclo cada **20 milisegundos**.
- Lo que importa es **cuánto dura la parte encendida** de cada pulso:
  - **~1 ms encendido** → un extremo del recorrido / motor a tope en un sentido.
  - **~1,5 ms** → posición central / motor parado (neutro).
  - **~2 ms** → el otro extremo / motor a tope en el otro sentido.

El servo lee ese ancho de pulso y coloca su brazo en el ángulo correspondiente. El
variador hace lo mismo pero con la potencia del motor.

> En la emisora insistíamos en que "la emisora no genera el PWM, solo manda
> números". Pues bien: **este es el sitio donde los números se vuelven pulsos**.
> Aquí, dentro del coche.

## LEDC: el generador de pulsos por hardware

El ESP32-C3 tiene un periférico llamado **LEDC** (pensado en origen para atenuar
LEDs, pero perfecto para esto) que genera señales PWM **por hardware**. Le dices la
frecuencia y el ancho de pulso, y él mantiene la señal solito, sin que el
procesador tenga que estar pendiente. Esto sustituye a la vieja librería
`ESP32Servo` de la versión Arduino.

Montamos **un temporizador a 50 Hz y dos canales** que cuelgan de él, uno para cada
salida:

| Salida | Pin (GPIO) | Canal LEDC | Rango de pulso | Neutro / centro |
|--------|-----------|------------|----------------|-----------------|
| Servo de dirección | **GPIO3** | `LEDC_CHANNEL_0` | 500 – 2500 µs | 90 (recto) |
| Variador (ESC) | **GPIO2** | `LEDC_CHANNEL_1` | 1000 – 2000 µs | 90 (parado) |

Fíjate en que **cada actuador tiene su propio rango de pulso**. Un servo típico
entiende de 500 a 2500 µs (recorrido amplio); un ESC estándar, de 1000 a 2000 µs.
Esos números salen del comportamiento de la vieja `ESP32Servo` con sus `attach`, y
aquí los reproducimos a mano.

### Del ángulo al ancho de pulso

El truco está en convertir un número de **0 a 180** (la escala clásica de los
servos) al ancho de pulso en microsegundos que le toca. Para el servo:

```c
// angulo 0-180 -> pulso servo (reproduce ESP32Servo.write con attach 500..2500)
static void aplicar_servo(uint8_t angulo) {
    uint32_t us = map_long(angulo, 0, 180, SERVO_US_MIN, SERVO_US_MAX);  // 500..2500
    pwm_pulso_us(CH_SERVO, us);
}
```

Y para el ESC, exactamente igual pero con su rango:

```c
// pwm 0-180 (90 = neutro) -> pulso ESC (reproduce ESP32Servo con attach 1000..2000)
static void aplicar_esc(uint8_t pwm) {
    uint32_t us = map_long(pwm, 0, 180, ESC_US_MIN, ESC_US_MAX);         // 1000..2000
    pwm_pulso_us(CH_ESC, us);
}
```

Ese `pwm_pulso_us` es el que traduce los microsegundos al lenguaje de LEDC (el
"duty", que es cuántas cuentas del temporizador está encendido) y aplica el cambio:

```c
static void pwm_pulso_us(ledc_channel_t canal, uint32_t us) {
    uint32_t duty = (uint32_t)(((uint64_t)us * LEDC_DUTY_FULL) / PERIODO_US);
    ledc_set_duty(LEDC_MODO, canal, duty);
    ledc_update_duty(LEDC_MODO, canal);
}
```

El temporizador trabaja con **14 bits de resolución** (16384 pasos por cada periodo
de 20 ms), de sobra para colocar el pulso con precisión fina.

> **Detalle del C3:** este chip solo tiene modo *low speed* en LEDC
> (`LEDC_LOW_SPEED_MODE`). No es una limitación real para 50 Hz; simplemente es lo
> que hay, y por eso lo verás fijado así en el código.

## Los números "al revés" del motor

Igual que en la emisora, el valor del motor va de **0 a 180 siendo 90 el punto
muerto**. Por defecto, *más* de 90 es acelerar hacia delante y *menos* de 90 es
frenar o ir marcha atrás. El ajuste `THROTTLE_INVERTED` de este receptor solo le
dice a la **barra de gas de los LEDs** qué lado es "acelerar" (no afecta al motor),
y debe ir coordinado con la emisora: si allí activas `MOTOR_INVERTIDO`, aquí pones
`THROTTLE_INVERTED = true`. El sentido de giro del motor en sí se invierte en la
emisora; cómo, lo ves en [Adaptarlo a tu coche](09-ADAPTARLO.md).

## Arranque en posición segura

Nada más configurar los canales, el receptor deja las dos salidas en un sitio
tranquilo antes de recibir la primera orden:

```c
aplicar_servo(SERVO_CENTRO);   // ruedas rectas
aplicar_esc(ESC_NEUTRO);       // motor parado
```

Así, en el instante en que enciendes el coche, el motor está quieto y las ruedas
rectas, pase lo que pase con la radio. Es la misma posición a la que vuelve el
[fail-safe](06-FAILSAFE.md) si se corta la señal.

## Armar el variador (calibración)

Un apunte práctico: casi todos los ESC (el **YS-60A-RTR** que uso aquí, o
cualquiera estándar) necesitan **ver el neutro un momento al encenderse** para
"armarse" (reconocer que están listos y hacer sus pitidos). Como el receptor pone
el ESC en neutro nada más arrancar, esto suele salir solo. Si tu variador no arma:

1. Enciende primero el receptor (que ya está mandando neutro).
2. Después dale corriente al variador.
3. Espera a los pitidos de "armado".

Si tu ESC tiene un modo de calibración de recorrido (los extremos de gas y freno),
sigue su manual una vez; a partir de ahí interpretará bien los pulsos que le manda
el C3.

---

« [Anterior: Recepción ESP-NOW](03-RECEPCION-ESP-NOW.md) · [📚 Índice](README.md) · [Siguiente: Los LEDs »](05-LEDS.md)
