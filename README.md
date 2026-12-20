# LumenVía — Iluminación ferroviaria (ESP32-C3 SuperMini)

**LumenVía** es un firmware para controlar 8 canales de iluminación LED
(edificios de una maqueta ferroviaria H0) mediante **DCC** o mediante
**ESP-NOW** como nodo hijo de una malla en estrella, con modo de configuración
web por WiFi, salida directa o tira WS2812B y actualización OTA.

## Características

- 8 canales independientes con estados OFF / ON / BLINK (no bloqueante con
  `millis()`), comportamiento fijo o parpadeo y periodo configurables por canal.
- **Modos de control de LEDs** (seleccionables en la web):
  - **Directo**: 8 salidas GPIO (MOSFET low-side, CN_LED1..CN_LED8).
  - **WS2812B**: tira de 8 LEDs en GPIO1 (un LED por canal, blanco fijo).
- **Modos de enlace excluyentes**:
  - **DCC**: una dirección base; los canales 1..8 usan `base .. base+7`
    (accesorios básicos 1..2044, decodificación con NmraDcc).
  - **ESP-NOW (nodo hijo)**: malla en estrella con un nodo root; el hijo conoce
    la MAC del root, se registra al arrancar, envía latidos (HEARTBEAT) y
    atiende los IDs globales `firstChannelId .. firstChannelId+7`.
- **Modo configuración web**: punto de acceso WiFi propio sin Internet, página
  móvil para ver los LED, pruebas manuales, configuración, guardar, restaurar
  valores por defecto y reiniciar.
- **Programación OTA**: actualización de firmware subiendo `firmware.bin` desde
  la propia página de configuración (particiones OTA app0/app1 de 1280 KB).
- Configuración persistente en NVS con CRC-32, valores por defecto y
  recuperación ante configuración inválida.
- Diagnóstico: registro de eventos, contadores, heap mínimo, latencia máxima del
  bucle, watchdog de tarea (TWDT 5 s).

## Hardware

- Placa: ESP32-C3 SuperMini (4 MB flash, USB CDC en GPIO18/19).
- Esquemático: `HW/Schematic_DCC_decoder_LEDs_ESP32.png`.
- Entrada DCC: optoacoplador TLP2361 (3,3 V) a GPIO4.
- Pulsador de configuración: SW1 a GND en GPIO3 (activo bajo, pull-up interno).
- Salidas LED: MOSFET N low-side en GPIO5,6,7,8,9,10,20,21 con cruce de pares
  compensado en firmware (ver tabla GPIO en `docs/DISENO.md`). LED indicador
  rojo en GPIO0 (activo bajo).
- Tira WS2812B (modo tira): línea de datos en GPIO1 (libre, no strapping),
  8 LEDs (canal i = LED i). En modo directo GPIO1 no se usa.
- Alimentación: 12 V en `CN_12V` → 78M05 → +5 V → placa.

## Estructura del proyecto

```
src/            aplicacion (main, hardware, led_output, config_manager,
                diagnostics, app_fsm, dcc_manager, espnow_manager,
                web_server, web_ui.h, bench_test)
lib/
  ilum_config/  modelo de configuracion v2, CRC y validacion (logica pura)
  ilum_lighting/LightingManager ON/OFF/BLINK (logica pura)
  ilum_commands/Command, mapa DCC/ESP-NOW y cola SPSC
  ilum_espnow/  protocolo ESP-NOW v2 (cabecera pura)
test/           pruebas unitarias en host (PlatformIO native + Unity)
docs/           DISENO.md, PROTOCOLO.md, VALIDACION.md
examples/
  espnow_sender/ emisor ESP-NOW de pruebas (simula el nodo root)
HW/             esquematico
```

## Compilación y carga

Requiere PlatformIO (`~/.platformio/penv/bin/pio`). Plataforma local
`espressif32` 55.03.312 (Arduino 3.3.12) y board `nologo_esp32c3_super_mini`.

```bash
# Firmware de produccion: compilar y cargar
~/.platformio/penv/bin/pio run -e esp32c3 -t upload
# Monitor USB CDC (115200 baudios)
~/.platformio/penv/bin/pio device monitor -b 115200

# Pruebas unitarias en host (config, iluminacion, comandos, protocolo)
~/.platformio/penv/bin/pio test -e native

# Entorno de banco: secuencia automatica para verificar las 8 salidas LED
~/.platformio/penv/bin/pio run -e bench -t upload

# Modo CONFIG forzado al arrancar, sin pulsador SW1 (solo pruebas)
~/.platformio/penv/bin/pio run -e configmode -t upload

# Emisor ESP-NOW de pruebas (segundo ESP32, simula el nodo root)
~/.platformio/penv/bin/pio run -d examples/espnow_sender -t upload
```

## Uso

### Arranque normal

Sin pulsar SW1 al encender, el dispositivo entra en modo `NORMAL` y solo
atiende el modo de enlace configurado (DCC o ESP-NOW). Los LED arrancan
apagados.

### Modo configuración web

1. Mantener pulsado SW1 mientras se enciende o reinicia la placa. En serie
   aparece `[FSM] INIT -> CONFIG`.
2. Conectar el móvil/PC al WiFi **`ILUM-XXXX`** (XXXX = últimos hex de la MAC)
   con contraseña **`ilum1234`**.
3. Abrir **http://192.168.4.1**.
4. Desde la página: ver estado de los LED, probar ON/OFF/BLINK, elegir el modo
   de control de LEDs (directo o tira WS2812B), elegir modo de enlace (DCC o
   ESP-NOW nodo hijo), configurar dirección base o MAC del root + primer ID de
   canal, comportamiento/periodo por canal, guardar, restaurar valores por
   defecto o reiniciar (salir de CONFIG).

En modo CONFIG la recepción DCC y ESP-NOW sigue activa (mismo canal de radio 1).

### Actualización OTA

1. Compilar el firmware (`pio run -e esp32c3`); el archivo a subir es
   `.pio/build/esp32c3/firmware.bin` (no usar `firmware.factory.bin`).
2. Entrar en modo CONFIG (SW1 pulsado al arrancar), conectar al AP y abrir la
   página web.
3. En la sección **Actualización de firmware (OTA)**, seleccionar el
   `firmware.bin` y pulsar **Actualizar firmware**.
4. El dispositivo valida la imagen, la instala en la partición OTA inactiva,
   responde y se reinicia con el nuevo firmware. Durante la subida se alimenta
   el watchdog; la recepción DCC/ESP-NOW se pausa mientras se escribe el flash.

### Protocolo ESP-NOW

Malla en estrella root ↔ nodos hijos (trama de 12 bytes, CRC-16): `SET_CHANNEL`
(root → hijos), `ANNOUNCE` (registro del hijo), `GET_INFO` (root → hijos) y
`HEARTBEAT` (latido del hijo cada 5 s). Detalle completo en
[`docs/PROTOCOLO.md`](docs/PROTOCOLO.md).

## Grabar desde GitHub Pages (ESP Web Tools, Chrome/Edge)

El repositorio incluye una página de grabación por navegador en `docs/`:

- `docs/index.html`: botón ESP Web Tools (`esp-web-tools@10.5.2`) con
  instrucciones.
- `docs/manifest.json`: manifiesto para `ESP32-C3` con la imagen combinada en
  la dirección `0`.
- `docs/firmware/lumenvia-esp32c3.factory.bin`: imagen factory generada desde
  `pio run -e esp32c3` (bootloader + particiones + `boot_app0` + aplicación).
- `tools/build_webflash.sh`: recompila y regenera el artefacto tras cambios de
  firmware (actualizar también `version` en `docs/manifest.json`).

Pasos (una sola vez):

1. Subir el repositorio a GitHub (rama `main`) y acceder a
   **Settings → Pages → Build and deployment**.
2. Elegir **Deploy from a branch**, rama `main`, carpeta `/docs` y guardar.
3. En 1–2 minutos la página queda en
   `https://<usuario>.github.io/<repo>/` (HTTPS obligatorio para Web Serial).

Para grabar: abrir esa URL en Chrome o Edge de escritorio, conectar la placa por
USB, pulsar **Conectar y grabar ESP32-C3** y seleccionar el puerto serie. Si no
detecta la placa, mantener pulsado BOOT (GPIO9) al conectar el USB y soltarlo
tras iniciar la grabación. La grabación reemplaza el firmware y puede borrar la
configuración NVS (valores por defecto: modo DCC, LEDs directos).

## Documentación

- [`docs/index.html`](docs/index.html): página de grabación web (GitHub Pages).
- [`docs/DISENO.md`](docs/DISENO.md): arquitectura, GPIO, configuración NVS,
  FSM, DCC, ESP-NOW, web, robustez y herramientas.
- [`docs/PROTOCOLO.md`](docs/PROTOCOLO.md): protocolo ESP-NOW v2 root ↔ nodo hijo.
- [`docs/VALIDACION.md`](docs/VALIDACION.md): procedimiento y matriz de pruebas
  en placa (T1–T26) incluida la prueba de larga duración.
- [`CLAUDE.md`](CLAUDE.md): especificación del proyecto y estado del repositorio.
