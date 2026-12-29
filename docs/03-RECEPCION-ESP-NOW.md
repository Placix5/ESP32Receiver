# 3. Recepción ESP-NOW

Todo lo que hace el coche empieza aquí: escuchando la radio. En este capítulo vemos
cómo el C3 se pone a la escucha, cómo reconoce a "su" emisora, por qué el código que
atiende cada paquete es tan corto y cómo el coche ha aprendido a
**contestar**.

## Qué es ESP-NOW (recordatorio rápido)

**ESP-NOW** es un protocolo de Espressif que usa la misma antena Wi-Fi del ESP32
pero **sin Wi-Fi de por medio**: no hay router, ni contraseña, ni conexión que
establecer. Es como gritar un mensaje corto directamente al otro chip por su nombre
(su dirección MAC). En la emisora se explica por qué gana al Bluetooth; aquí nos
centramos en el lado que **recibe**.

Lo bonito del receptor es que **no inicia nada**. Solo se prepara y se queda a la
espera:

```c
esp_now_init();
esp_now_register_recv_cb(on_data_recv);   // "cuando llegue algo, llama a esta función"
```

A partir de ahí, cada vez que entra un paquete por la antena, ESP-NOW llama solo a
`on_data_recv`. El coche no pregunta ni sondea: reacciona.

> Eso sigue siendo verdad aunque ahora también mande telemetría de vuelta. El coche
> **nunca inicia la conversación**: solo responde a quien ya le ha hablado. Si la
> emisora está apagada, el receptor no emite nada.

## La MAC: cómo la emisora sabe a quién hablarle

Cada ESP32 tiene una **dirección MAC** única, como una matrícula. En este proyecto
la emisora no manda los paquetes "a todo el que escuche", sino **directamente a la
MAC de este coche** (a esto se le llama *unicast*). Es más limpio y fiable que el
broadcast: solo habla con tu receptor.

¿Y cómo sabe la emisora cuál es tu MAC? Se la tienes que decir tú. Por eso el
receptor, nada más arrancar, **la imprime por el monitor**:

```c
uint8_t mac[6];
esp_wifi_get_mac(WIFI_IF_STA, mac);
ESP_LOGI(TAG, "MAC WiFi STA (esta es la que va en client_mac del emisor): "
              "%02X:%02X:%02X:%02X:%02X:%02X", ...);
```

El flujo de emparejamiento es sencillo:

```mermaid
flowchart LR
    A[Flasheas el receptor] --> B[Lees su MAC en el monitor]
    B --> C[La copias en client_mac<br/>del código de la emisora]
    C --> D[Reflasheas la emisora]
    D --> E[Ya se hablan solo entre ellos]
```

> **Es la MAC de la interfaz STA.** El receptor arranca el Wi-Fi en modo estación
> (`WIFI_MODE_STA`) y es esa MAC la que cuenta. Si por lo que sea cambias de placa,
> tendrás que actualizar `client_mac` en la emisora con la nueva.

> **Y esto es lo único que hay que configurar a mano.** Para el camino de vuelta
> **no tienes que apuntar ninguna MAC en ninguna parte**: el receptor se entera de la
> dirección de la emisora leyéndola del propio paquete que le llega. Lo vemos justo
> abajo.

## La velocidad de la radio

El código activa el modo **Long Range** de Espressif:

```c
esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_LR);
```

Pero ojo, que esto engaña: **los paquetes ESP-NOW siguen yendo a 1 Mbps**, la velocidad
normal. Lo comprobé midiendo en las dos placas. Las velocidades de Long Range hay que
pedirlas aparte, y en las pruebas fueron más lentas sin evitar ningún fallo, así que se
queda como está. La tabla está en la
[documentación de la emisora](https://github.com/Placix5/ESP32Transmitter/blob/master/docs/04-COMUNICACION-ESP-NOW.md).

> Deja esta línea igual en las dos placas: así está probado. Lo que sí es imprescindible
> es que las dos estén en el **mismo canal**.

## Sin power save: recibir sin pestañear

Por defecto, el Wi-Fi del ESP32 ahorra energía "echando cabezaditas" (modem-sleep):
apaga la radio a ratitos para gastar menos. Para un coche de RC eso es veneno,
porque un paquete que llega mientras la radio duerme se pierde o se retrasa. Así que
lo desactivamos:

```c
esp_wifi_set_ps(WIFI_PS_NONE);   // nada de dormir: la radio siempre despierta
```

Gastamos un poco más, pero recibimos sin latencia y sin huecos. En un aparato que
gobierna un motor, la fiabilidad manda sobre el consumo.

## El callback: entra, copia y sale

Cuando llega un paquete, se ejecuta esta función. Fíjate en lo poco que hace, incluso
después de haberle añadido la parte de la telemetría:

```c
static void on_data_recv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
    if (len == (int)sizeof(MensajeRadio)) {
        MensajeRadio m;
        memcpy(&m, data, sizeof(m));
        if (!paquete_valido(info, &m)) return;   // ¿es de nuestra emisora y tiene sentido?

        portENTER_CRITICAL(&rxMux);        // cerramos la puerta un instante
        estadoRx = m;
        hayNuevas = true;
        ultimoPaquete = millis();          // reloj del fail-safe: llegada real
        portEXIT_CRITICAL(&rxMux);

        ultimo_t_ms = m.t_ms;                                   // para el eco de latencia
        if (info->rx_ctrl) ultimo_rssi = info->rx_ctrl->rssi;   // RSSI de este paquete

        if (!emisora_conocida) {                                // aprende la MAC del emisor
            memcpy(emisora_mac, info->src_addr, 6);
            emisora_conocida = true;
        }
    }
}
```

Los detalles que importan:

- **Comprueba el tamaño** (`len == sizeof(MensajeRadio)`). Si llega un paquete que
  no mide exactamente **8 bytes**, lo ignora. Es una defensa barata contra basura o
  contra otro emisor que hable otro idioma... **y también contra tu propia emisora si
  la dejaste sin reflashear** (ver el aviso al final del capítulo).
- **Comprueba quién habla y qué dice** (`paquete_valido`). Descarta los *broadcast*, los
  valores imposibles (modo mayor que 2, motor o ángulos por encima de 180) y todo lo que
  no venga de la emisora que ya conoce. Un paquete descartado tampoco cuenta como señal
  para el fail-safe.
- **Solo copia y marca.** No mueve el servo, no toca los LEDs, no hace cuentas y,
  muy importante, **no manda la telemetría**. Ese trabajo lo hará la tarea de
  control. ¿Por qué? Porque este callback corre dentro de la tarea de Wi-Fi, y si se
  entretiene, la propia recepción de radio se resiente. Lo desarrollamos en
  [FreeRTOS](07-FREERTOS.md).
- **Apunta la hora** en `ultimoPaquete`. Ese sello de tiempo es el latido que
  vigila el [fail-safe](06-FAILSAFE.md): mientras siga actualizándose, el coche
  sabe que la emisora está viva.
- **Se guarda tres cosas más para el camino de vuelta:** el `t_ms` del emisor, el
  RSSI de este paquete y, la primera vez, la MAC de quien le habla.

El `portENTER_CRITICAL` / `portEXIT_CRITICAL` es una cerradura minúscula para que
la tarea de control no lea el estado justo mientras el callback lo está escribiendo.
Lo explicamos en [FreeRTOS](07-FREERTOS.md).

## La telemetría de vuelta

Aquí está la novedad grande: el enlace ya no es de un solo sentido. El coche le
devuelve a la emisora, cinco veces por segundo, dos datos:

| Dato | De dónde sale | Para qué |
|------|---------------|----------|
| `t_ms_eco` | El `t_ms` que venía en el último paquete de control, devuelto **sin tocar** | La emisora resta y saca la **latencia ida y vuelta (RTT)** |
| `rssi_coche` | `info->rx_ctrl->rssi` del último paquete recibido | La **fuerza de señal en dBm** que ve el coche |

### El eco: medir la latencia con un solo reloj

Medir el tiempo entre dos placas es un clásico incómodo: cada una tiene su propio
reloj y no están sincronizados, así que restar "su hora" menos "mi hora" no significa
nada. El truco de toda la vida para esquivarlo es el **eco**:

1. La emisora sella el paquete con su reloj (`t_ms = millis()`) justo antes de
   enviarlo.
2. El coche lo recibe, **no lo interpreta**, se lo guarda en `ultimo_t_ms`.
3. Cuando le toca contestar, lo mete en el paquete de vuelta tal cual.
4. La emisora recibe el eco, hace `millis() - t_ms_eco` y ya está: eso es el tiempo
   que ha tardado el viaje completo, ida y vuelta.

Todas las cuentas se hacen con **el mismo reloj, el de la emisora**. El del coche no
entra en la ecuación, así que no hay nada que sincronizar. Y como el receptor no
interpreta ese campo, tampoco puede equivocarse con él.

### El RSSI viene gratis

El RSSI (*Received Signal Strength Indicator*) es la potencia con la que ha llegado
el paquete, en dBm. Y la parte buena es que **no hay que hacer nada para medirlo**: el
Wi-Fi del ESP32 ya lo mide en cada paquete y ESP-NOW nos lo entrega en el propio
callback, dentro de la estructura de información de recepción:

```c
if (info->rx_ctrl) ultimo_rssi = info->rx_ctrl->rssi;
```

Ese `info->rx_ctrl` es la "cabecera" de radio del paquete que acaba de llegar (la
comprobación de que no sea nulo es simple prudencia). Valores típicos: alrededor de
**-40 dBm** con el coche a tu lado, **-70/-80 dBm** a media distancia, y a partir de
**-95 dBm** ya estás rascando el borde del alcance. Como es un número negativo, el
campo es `int8_t`.

> **Ojo a qué RSSI es este:** el que ve **el coche** de los paquetes de la emisora, no
> el que ve la emisora del coche. Es el que interesa, porque el enlace crítico es el
> de las órdenes: si el coche oye mal, el coche se queda sin instrucciones.

### Aprender la MAC: el coche contesta a quien le habla

Para mandar algo por ESP-NOW hace falta la MAC del destinatario. Podríamos haber
puesto la MAC de la emisora a mano en el código del receptor... pero sería un `#define`
más que tocar, otro sitio donde equivocarse y otra razón para reflashear si cambias de
placa.

No hace falta: **la MAC del remitente viene en cada paquete recibido**, en
`info->src_addr`. Así que el receptor se la queda la primera vez y a partir de ahí ya
sabe a quién responder:

```c
static uint8_t emisora_mac[6];               // MAC del emisor, aprendida del propio paquete
static volatile bool emisora_conocida = false;
```

Desde ese momento, y **hasta que lo apagues**, el coche solo obedece a esa emisora. Si
cambias de emisora, reinicia el coche y aprenderá la nueva sin que toques una línea.
Esto evita que obedezca a otra por accidente, pero no protege de alguien que falsifique
la MAC a propósito; para eso haría falta cifrar el enlace.

### El peer, una sola vez

ESP-NOW no te deja enviar a una MAC "a pelo": antes hay que **registrarla como peer**.
La tarea de control lo hace en cuanto conoce la emisora, y solo la primera vez:

```c
esp_now_peer_info_t p = { 0 };
memcpy(p.peer_addr, emisora_mac, 6);
p.channel = 0;          // 0 = "el canal en el que ya estoy"
p.encrypt = false;      // sin cifrar (pendiente, ver la hoja de ruta)
if (esp_now_add_peer(&p) == ESP_OK || esp_now_is_peer_exist(emisora_mac)) {
    peerListo = true;
}
```

Dos cosas de ahí. El `channel = 0` significa "usa el canal actual", que es lo que
queremos: el paquete de control acaba de llegar por ese canal, así que la respuesta
tiene que salir por el mismo. Y el `|| esp_now_is_peer_exist(...)` es un cinturón de
seguridad: si el peer ya estaba añadido, `esp_now_add_peer` devuelve error, pero para
nosotros eso también es un éxito: lo que nos importa es que **esté**, no quién lo
puso.

### Cada 200 ms, desde la tarea de control

El envío vive en el paso 5 de `control_task`, no en el callback:

```c
if (peerListo && (ahora - tUltimaTelem >= 200)) {
    tUltimaTelem = ahora;
    Telemetria t = { .t_ms_eco = ultimo_t_ms, .rssi_coche = ultimo_rssi };
    esp_now_send(emisora_mac, (uint8_t *)&t, sizeof(t));
}
```

**200 ms son unos 5 Hz.** Es a propósito, y por dos motivos:

- **No molestar.** El control va a 50 Hz y es lo único que de verdad importa. Con 5
  paquetitos de 5 bytes por segundo, el canal de vuelta es un susurro al lado del
  flujo de órdenes: no le roba tiempo de antena de forma apreciable.
- **De sobra para lo que es.** Estás mirando un número en una pantalla. Refrescar la
  cobertura y el ping cinco veces por segundo ya se ve fluido; a nadie le hace falta
  más.

Y ojo al reparto de responsabilidades: **el coche solo aporta los datos crudos**. La
resta de la latencia, las barritas de cobertura y el `PING: xx MS` los hace y los
pinta la [emisora](https://github.com/Placix5/ESP32Transmitter) en su OLED. El
receptor no muestra nada porque no tiene pantalla, y así sigue siendo el lado sencillo.

## ⚠️ Aviso: al crecer el paquete, hay que flashear los dos lados

Este es el error con el que te vas a topar si actualizas solo una placa. El paquete de
control ha pasado de **7 a 8 bytes**, y los dos extremos comprueban el tamaño de lo
que reciben:

```c
if (len == (int)sizeof(MensajeRadio)) { /* ...solo entonces lo hace caso... */ }
```

Esa comprobación es buena, te protege de basura, pero también es implacable: si la
emisora sigue mandando 7 bytes, el receptor los **descarta en silencio**. Sin error,
sin aviso, sin log. Desde fuera lo que ves es un coche encendido, con los LEDs
apagados y el fail-safe puesto, que no responde al mando. Y te vuelves loco buscando un
problema de radio que no existe.

Así que la regla es simple: **si actualizas el receptor, actualiza también la
emisora** (y al revés). Los dos repositorios van a la par en este punto.

---

« [Anterior: Arquitectura](02-ARQUITECTURA.md) · [📚 Índice](README.md) · [Siguiente: PWM: servo y ESC »](04-PWM-SERVO-Y-ESC.md)
