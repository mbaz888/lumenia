# LumenVía — Protocolo ESP-NOW (malla en estrella root ↔ nodos hijos, v2)

Protocolo binario compacto y extensible entre el **nodo root** (controlador
central de la maqueta) y los **nodos hijos** de iluminación como este
ESP32-C3. El root distribuye los comandos a todos los hijos; cada hijo conoce
la MAC del root para registrarse en la malla al arrancar y mantener su estado
vivo mientras se ejecuta. Implementación: `lib/ilum_espnow/espnow_protocol.h`.

## 1. Numeración de canales

- Cada nodo hijo controla **8 canales** con IDs globales consecutivos:
  `firstChannelId .. firstChannelId + 7` (uint16, `1..65528`).
- `firstChannelId` es el ID del canal 1 local (CN_LED1); se configura en la
  web del nodo hijo (p. ej. hijo A: 1 → canales 1..8; hijo B: 9 → canales
  9..16).
- El root conoce la numeración por los mensajes `ANNOUNCE`/`HEARTBEAT` (MAC
  del hijo + `firstChannelId` + nº de canales).
- Canal de radio fijo para el root y todos los hijos: **1** (`ilum::kRadioChannel`).

## 2. Trama

12 bytes, little-endian (ESP32):

| Offset | Tamaño | Campo | Descripción |
|--------|--------|-------|-------------|
| 0 | 2 | `magic` | `0x49 0x4C` ("IL") |
| 2 | 1 | `version` | `2` |
| 3 | 1 | `type` | `0x01` SET_CHANNEL, `0x02` ANNOUNCE, `0x03` GET_INFO, `0x04` HEARTBEAT, `0x05` SET_BRIGHTNESS, `0x06` SEQ_CONTROL |
| 4 | 2 | `sequence` | contador del emisor (diagnóstico) |
| 6 | 4 | `data[4]` | según `type` |
| 10 | 2 | `crc16` | CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF) sobre bytes 0..9 |

## 3. Tipos de mensaje

### 0x01 SET_CHANNEL (root → hijos)

| `data` | Contenido |
|--------|-----------|
| `[0..1]` | ID global del canal (uint16 LE, 1..65535) |
| `[2]` | acción: `0` = OFF, `1` = ON, `2` = BLINK |
| `[3]` | override de fader (código, ver §4) |

- El root puede difundir el comando a todos los hijos (broadcast) o dirigirlo
  a un hijo concreto (unicast). Cada hijo ejecuta el comando solo si
  `channelId` está en `[firstChannelId, firstChannelId + 7]`; los IDs de otros
  hijos se ignoran en silencio. Solo se aceptan tramas cuya MAC origen sea la
  del root configurado.
- `ON` aplica el comportamiento configurado del canal (fijo o parpadeo) y el
  nivel de brillo actual del canal (100 % tras el arranque); `OFF` apaga con
  fader; `BLINK` fuerza parpadeo con el periodo configurado. Último comando
  gana.

### 0x02 ANNOUNCE (hijo → root) — registro en la malla

| `data` | Contenido |
|--------|-----------|
| `[0..1]` | `firstChannelId` (uint16 LE) |
| `[2]` | número de canales del nodo hijo (`8`) |
| `[3]` | reservado (0) |

- El hijo lo envía al arrancar (registro en la malla), al cambiar la
  configuración (`rootMac` o `firstChannelId`) y como respuesta a `GET_INFO`.
- Destino: unicast a la MAC del root (peer registrado en el hijo).

### 0x03 GET_INFO (root → hijos)

`data` = 0. Cada hijo responde con un `ANNOUNCE` inmediato dirigido al root.
Útil para que el root redescubra los nodos hijos tras un reinicio.

### 0x04 HEARTBEAT (hijo → root) — estado vivo

| `data` | Contenido |
|--------|-----------|
| `[0..1]` | `firstChannelId` (uint16 LE) |
| `[2]` | nº de canales del nodo hijo (`8`) |
| `[3]` | reservado (0) |

- El hijo lo envía cada **5 s** mientras el modo ESP-NOW está activo para
  mantener su estado vivo en la malla (el root puede marcar un hijo como
  desconectado si deja de recibir latidos).
- Incluye la numeración (igual que `ANNOUNCE`), por lo que el root puede
  registrar un hijo aunque se pierda el `ANNOUNCE` inicial.

### 0x05 SET_BRIGHTNESS (root → hijos) — brillo 0..100 %

| `data` | Contenido |
|--------|-----------|
| `[0..1]` | ID global del canal (uint16 LE, 1..65535) |
| `[2]` | brillo en porcentaje: `0..100` |
| `[3]` | override de fader (código, ver §4) |

- Fija el nivel de brillo del canal (el valor está entre **0 y 100**, no
  0..255). Un valor `> 0` enciende el canal si estaba apagado y hace fader
  hasta el nuevo brillo; un valor `0` apaga el canal conservando el último
  nivel ON (un `ON` posterior vuelve a ese nivel).
- El brillo se aplica también a la fase encendida del parpadeo.
- Igual que `SET_CHANNEL`, los IDs de otros hijos se ignoran en silencio y
  solo se aceptan tramas del root configurado.

### 0x06 SEQ_CONTROL (root → hijos) — control de la secuencia

| `data` | Contenido |
|--------|-----------|
| `[0]` | operación: `0` = STOP, `1` = START, `2` = JUMP |
| `[1]` | paso destino `0..9` (solo para JUMP) |
| `[2..3]` | reservado (0) |

- `START`: inicia la secuencia configurada en el nodo desde el paso 0.
- `JUMP`: salta al paso indicado (si la secuencia estaba detenida, la inicia
  en ese paso).
- `STOP`: detiene la secuencia y apaga todos los canales (con el fader
  configurado).
- La secuencia (hasta 10 pasos de 30 s, cíclica, con acciones por canal:
  apagado, encendido, flash TV, flash fluorescente averiada) se define y
  guarda en la web del nodo (NVS). Si el nodo no tiene pasos definidos o el
  paso pedido está fuera de la secuencia, la orden se ignora y se registra en
  diagnóstico.
- Un comando manual (`SET_CHANNEL`/`SET_BRIGHTNESS`) sobre un canal cancela la
  secuencia en curso: los canales que estaban en flash se apagan con fader y
  el resto conserva su estado.

## 4. Código de override de fader (`data[3]`)

Aplicable a `SET_CHANNEL` y `SET_BRIGHTNESS`:

| Código | Fader aplicado |
|--------|----------------|
| `0` | fader configurado del canal (por defecto 1000 ms) |
| `1..254` | `código × 100 ms` (máx. 25400 ms) |
| `255` | instantáneo (0 ms) |

## 5. Validación en el nodo hijo

Orden: tamaño (12) → magic → versión (2) → tipo conocido → CRC-16 → payload
según tipo → MAC origen == `rootMac` configurado → ID de canal dentro del rango
del hijo. Cualquier fallo descarta la trama y se contabiliza
(`espnowRejected` / `espnowUnauthorized`).

Validación de payload:

- `SET_CHANNEL`: `channelId >= 1`, acción `0..2`.
- `SET_BRIGHTNESS`: `channelId >= 1`, brillo `0..100`.
- `SEQ_CONTROL`: operación `0..2`; si es JUMP, paso `0..9`.
- `ANNOUNCE`/`HEARTBEAT`: `firstChannelId` en `1..65528`, nº de canales `1..8`.

Todos los canales del nodo root están permitidos (no hay máscara de canales).
En el nodo hijo solo está activo el modo ESP-NOW (el modo DCC es excluyente).

## 6. Ejemplo de flujo

```
Hijo A (MAC A, first=1) -> root: ANNOUNCE {01 00 08 00}   // registro al arrancar
Hijo A (MAC A, first=1) -> root: HEARTBEAT {01 00 08 00}  // cada 5 s
Hijo B (MAC B, first=9) -> root: ANNOUNCE {09 00 08 00}
root -> broadcast: SET_CHANNEL {05 00 01 00}          // global 5 ON, A lo aplica; B lo ignora
root -> broadcast: SET_CHANNEL {0C 00 02 1E}          // global 12 BLINK, fader 30*100=3000 ms, B lo aplica
root -> broadcast: SET_BRIGHTNESS {01 00 32 FF}       // global 1 al 50 %, instantáneo, A lo aplica
root -> broadcast: SEQ_CONTROL {01 00 00 00}          // START de la secuencia en todos los hijos
root -> broadcast: SEQ_CONTROL {02 03 00 00}          // JUMP al paso 3 (índice 3 = paso 4)
root -> broadcast: GET_INFO                           // ambos hijos responden ANNOUNCE
```

El emisor de pruebas `examples/espnow_sender/` implementa este lado root de
forma mínima (imprime ANNOUNCE y HEARTBEAT de los hijos y envía comandos
`SET_CHANNEL`, `SET_BRIGHTNESS`, `GET_INFO` y `SEQ_CONTROL`).
