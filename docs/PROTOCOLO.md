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
| 3 | 1 | `type` | `0x01` SET_CHANNEL, `0x02` ANNOUNCE, `0x03` GET_INFO, `0x04` HEARTBEAT |
| 4 | 2 | `sequence` | contador del emisor (diagnóstico) |
| 6 | 4 | `data[4]` | según `type` |
| 10 | 2 | `crc16` | CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF) sobre bytes 0..9 |

## 3. Tipos de mensaje

### 0x01 SET_CHANNEL (root → hijos)

| `data` | Contenido |
|--------|-----------|
| `[0..1]` | ID global del canal (uint16 LE, 1..65535) |
| `[2]` | acción: `0` = OFF, `1` = ON, `2` = BLINK |
| `[3]` | reservado (0) |

- El root puede difundir el comando a todos los hijos (broadcast) o dirigirlo
  a un hijo concreto (unicast). Cada hijo ejecuta el comando solo si
  `channelId` está en `[firstChannelId, firstChannelId + 7]`; los IDs de otros
  hijos se ignoran en silencio. Solo se aceptan tramas cuya MAC origen sea la
  del root configurado.
- `ON` aplica el comportamiento configurado del canal (fijo o parpadeo);
  `BLINK` fuerza parpadeo con el periodo configurado. Último comando gana.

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

## 4. Validación en el nodo hijo

Orden: tamaño (12) → magic → versión (2) → tipo conocido → CRC-16 → payload
según tipo → MAC origen == `rootMac` configurado → ID de canal dentro del rango
del hijo. Cualquier fallo descarta la trama y se contabiliza
(`espnowRejected` / `espnowUnauthorized`).

Todos los canales del nodo root están permitidos (no hay máscara de canales).
En el nodo hijo solo está activo el modo ESP-NOW (el modo DCC es excluyente).

## 5. Ejemplo de flujo

```
Hijo A (MAC A, first=1) -> root: ANNOUNCE {01 00 08 00}   // registro al arrancar
Hijo A (MAC A, first=1) -> root: HEARTBEAT {01 00 08 00}  // cada 5 s
Hijo B (MAC B, first=9) -> root: ANNOUNCE {09 00 08 00}
root -> broadcast: SET_CHANNEL {05 00 01 00}   // global 5 -> A lo aplica; B lo ignora
root -> broadcast: SET_CHANNEL {0C 00 02 00}   // global 12 -> B lo aplica; A lo ignora
root -> broadcast: GET_INFO                     // ambos hijos responden ANNOUNCE
```

El emisor de pruebas `examples/espnow_sender/` implementa este lado root de
forma mínima (imprime ANNOUNCE y HEARTBEAT de los hijos y envía comandos).
