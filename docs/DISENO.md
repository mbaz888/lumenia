# LumenVía — Diseño del firmware (ESP32-C3 SuperMini)

Documento vivo con las decisiones técnicas adoptadas. Se amplía en cada hito.

## 1. Hardware y asignación de GPIO

Board: **ESP32C3-SUPERMINI M** (4 MB flash, USB CDC en GPIO18/19).
Esquemático: `HW/Sch_LumenVia.png` (revisión 1.0: ULN2803A en las 8 salidas,
TLP2361 en DCC y asignación de GPIO sin pines de strapping en los canales;
machea con la tabla de abajo).

| GPIO | Función firmware | Notas |
|------|------------------|-------|
| GPIO0 | CN_LED1 (canal 1) | No strapping |
| GPIO1 | CN_LED2 (canal 2) | No strapping |
| GPIO2 | WS2812B datos (modo tira) | Strapping: pull-up externo 10k a 3V3 |
| GPIO3 | Pulsador SW1 | A GND, pull-up interno, activo bajo |
| GPIO4 | DCC_IN | Salida del optoacoplador TLP2361 (3,3 V) |
| GPIO5 | CN_LED3 (canal 3) | No strapping |
| GPIO6 | CN_LED4 (canal 4) | No strapping |
| GPIO7 | CN_LED5 (canal 5) | No strapping |
| GPIO8 | LED indicador rojo | Strapping: activo bajo + pull-up externo 10k a 3V3 |
| GPIO9 | Reservado para BOOT de la placa | Strapping; no se usa en firmware |
| GPIO10 | CN_LED6 (canal 6) | Strapping JTAG solo si se graba EFUSE_STRAP_JTAG_SEL |
| GPIO20 | CN_LED7 (canal 7) | UART0 RX (no se usa UART0) |
| GPIO21 | CN_LED8 (canal 8) | UART0 TX (no se usa; el log ROM puede dar un parpadeo breve) |
| 3V3 | V33 | Alimentación del optoacoplador y circuito de entrada |
| GND | GND | Común con 12 V y 5 V |
| 5V | +5V | 78M05 desde VIN_12V |

Polaridad de salidas LED: MOSFET N low-side o ULN2803 open-collector;
**GPIO HIGH = LED encendido** (confirmado D1: el LED se alimenta desde la
tensión positiva y CN_LEDx pin 1 hunde corriente). Con ULN2803 la entrada
lleva ~10 kΩ a GND, así que en reset los canales quedan apagados; por eso los
8 canales están en pines no-strapping. COM del ULN2803 a la tensión de la
carga (12 V o 5 V, nunca inferior a la de los LEDs).

Mapeo lógico: índice 0..7 = canal 1..8 = CN_LED1..CN_LED8, directo (sin cruce).
Tabla en `include/hardware.h` (`kChannelPins`).

Salidas directas con brillo: PWM por software a 200 Hz (100 niveles, 0..100 %)
generado por un GPTimer a 20 kHz (el ESP32-C3 solo dispone de 6 canales LEDC).
La ISR del timer escribe directamente los registros `GPIO.out_w1ts/w1tc` y
está marcada `IRAM_ATTR`.

## 2. Configuración persistente (`lib/ilum_config`, `src/config_manager`)

- Almacenamiento: NVS `Preferences`, namespace `ilum`, clave `cfg`,
  un único blob binario `ilum::ConfigData` (172 bytes, versión 4).
- Modos de enlace **excluyentes** (`linkMode`): `0 = DCC`, `1 = ESP-NOW`.
- Modo de control de LEDs (`ledMode`): `0 = directo` (8 GPIO, CN_LED1..8),
  `1 = tira WS2812B` (8 LEDs en GPIO2).
- Campos: `magic` ("ILUM"), `version`, `size`, `linkMode`, `ledMode`,
  `dccBaseAddress` (modo DCC: dirección del canal 1; canal i = base + i,
  rango 1..2037), `firstChannelId` (modo ESP-NOW: ID global del canal 1;
  IDs first..first+7, rango 1..65528), `rootMac` (modo ESP-NOW: MAC unicast
  del nodo root), `sequenceStepCount` (0..10 pasos), 8 × `ChannelConfig` de
  8 bytes (`blinkPeriodMs` 100..60000, `fadeMs` 0..60000 con 0 = instantáneo,
  `behavior` steady/blink), 10 × `SequenceStepConfig` de 8 bytes (una acción
  `SequenceAction` por canal: 0 apagado, 1 encendido, 2 flash TV, 3 flash
  fluorescente) y `crc32` (CRC-32). Canal de radio fijo:
  `ilum::kRadioChannel = 1` (ya no es configurable).
- Valores por defecto: modo DCC, LEDs directos, base 1 (direcciones 1..8),
  `firstChannelId` 1, `rootMac` a ceros, parpadeo 1000 ms, fader 1000 ms,
  comportamiento fijo, sin secuencia (0 pasos).
- `validate()` comprueba magic, versión, tamaño, CRC-32, campos de canal
  (`blinkPeriodMs`, `fadeMs`, `behavior`), secuencia (`sequenceStepCount` y
  acciones 0..3 solo en los pasos activos) y los campos del modo activo
  (DCC: `dccBaseAddress`; ESP-NOW: `rootMac` unicast y `firstChannelId`;
  siempre `ledMode`). Una configuración almacenada inválida nunca se aplica:
  se usan los valores por defecto en RAM y se pasa por el estado RECOVERY.
  Configuraciones v1/v2/v3 previas se detectan como versión no soportada y
  caen a valores por defecto; al guardar desde la web se persiste en v4.
- Primer arranque (sin clave en NVS): se guardan los valores por defecto una
  única vez. Configuración corrupta: no se sobrescribe automáticamente.
- Escritura solo explícita (`save()`) y se omite si el contenido no ha cambiado
  respecto a la última copia persistida (evita desgaste de flash).

## 3. Máquina de estados (`src/app_fsm`)

```
INIT ──(pulsador mantenido al arrancar)──> CONFIG
  │
  ├──(config NVS inválida)──> RECOVERY ──> NORMAL
  └──(caso normal)──────────> NORMAL
```

- `CONFIG`: AP WiFi + WebServer activos (`web_server::begin`); DCC y ESP-NOW
  siguen activos compartiendo el canal 1. Se sale reiniciando (botón de la web
  o corte de alimentación). `configmode` (entorno de desarrollo) fuerza este
  estado sin pulsar SW1.
- `RECOVERY`: registra el aviso y pasa a `NORMAL` con los valores por defecto
  activos en RAM.

## 4. Diagnóstico (`src/diagnostics`)

- Buffer circular estático de 24 eventos (`timeMs`, `sequence`, nivel, texto
  de 60 caracteres). Sin asignación dinámica.
- Salida en tiempo real por USB CDC y volcado completo en el arranque.
- Contadores en `diagnostics::Stats` (DCC, ESP-NOW, configuración).
- No seguro desde ISR: solo se llama desde `setup()`/`loop()`.

## 5. Secuencia de arranque (`src/main.cpp`)

1. `Serial.begin(115200)` (USB CDC, sin esperar al host).
2. `hardware::begin()`: salidas LED apagadas, LED indicador apagado,
   pulsador con pull-up, entrada DCC como input.
3. `diagnostics::begin()`, cabecera de arranque y evento `[APP] Arranque`
   (motivo de reset y heap).
4. `config_manager::load()` y registro del resultado (valores por defecto
   guardados en primer arranque).
5. `hardware::detectConfigButtonAtBoot()` (antirrebote 50 ms, solo en
   inicialización; `FORCE_CONFIG_MODE` en el entorno `configmode`).
6. `lighting.begin()` y `led_output::begin()`: los 8 canales arrancan
   apagados (salida directa con PWM o tira WS2812B segun `ledMode`).
7. Transición inicial de la FSM; si CONFIG se inicia antes el AP y el
   servidor web (`web_server::begin`, modo `WIFI_AP_STA`).
8. `dcc_manager::begin()` y `espnow_manager::begin()` según `linkMode`
   (excluyentes; ambos encolan en la misma `CommandQueue`).
9. `bench_test::begin()` solo en entorno `bench`; volcado de diagnóstico;
   `enableLoopWDT()` (watchdog de tarea).
10. `loop()`: métrica de latencia; `dcc_manager::update()` y
    `espnow_manager::update()`; vaciado de la cola hacia `LightingManager`;
    `LightingManager::tick()`, brillo 0..100 % de cada canal a
    `led_output::applyLevels()` (PWM por software o WS2812B); transición
    RECOVERY→NORMAL; `web_server::update()` en CONFIG; latido cada 5 s con
    estado, DCC, ESP-NOW, heap libre/mínimo y `loopMax`.

## 6. Control de iluminación (`lib/ilum_lighting`, `include/led_output.h`)

- `LightingManager` es lógica pura (sin Arduino). Los módulos de comunicación
  solo encolan `commands::Command`; `main` los aplica en `loop()` llamando a
  `setCommand()`, `setBrightness()` o a la API de secuencias. La salida física
  se expone como brillo 0..100 % por canal (`outputBrightness(i)`).
- Comandos absolutos por canal: `kOff`, `kOn`, `kBlink`. Último comando gana;
  cada canal guarda su `Source` (DCC, ESP-NOW, WEB, BENCH, SEQ).
- **Brillo 0..100 %**: nivel interno 0..1000 (resolución 0,1 %). Cada canal
  conserva su nivel ON (`brightnessLevel`, 100 % al arrancar). `kOn` enciende
  al nivel actual; `setBrightness(p)` con p > 0 fija el nivel y enciende el
  canal si estaba apagado; p = 0 apaga conservando el último nivel. La fase
  encendida del parpadeo usa ese nivel.
- **Fader**: interpolación lineal entre el nivel visible y el objetivo durante
  `fadeMs` del canal (configurable por canal en la web, por defecto 1000 ms,
  0 = instantáneo) o un override por comando (`kUseChannelFadeMs` = usar el
  del canal; 0 = instantáneo; otro valor = ms). Aplica a ON, OFF, cambios de
  brillo y transiciones de secuencia.
- `kOn` aplica el comportamiento configurado del canal (`behavior`):
  `kBehaviorSteady` → encendido fijo; `kBehaviorBlink` → parpadea con
  `blinkPeriodMs`. `kBlink` fuerza parpadeo con `blinkPeriodMs`. Fase
  encendida `[0, period/2)`, apagada `[period/2, period)`; repetir el mismo
  comando no reinicia la fase. Aritmética `uint32_t` segura ante desbordamiento
  de `millis()`.
- **Secuencias**: hasta 10 pasos de 30 s (`kSequenceStepDurationMs`), cíclicas
  (`step = (step + elapsed/30000) % count`). Cada paso define por canal:
  `Apagado`, `Encendido fijo` (al nivel de brillo del canal, ignorando el
  parpadeo configurado), `Flash TV` (cambios aleatorios de brillo 30..100 %
  cada 60..279 ms) o `Flash fluorescente averiada` (alternancia 0/100 % con
  duraciones cortas 30..150 ms y ocasionales largas 300..2000 ms). El patrón
  usa un PRNG xorshift32 con semilla por canal/paso/tiempo. API:
  `startSequence()`, `jumpSequenceStep()`, `stopSequence()`. Un comando manual
  sobre un canal cancela la secuencia: los canales en flash se apagan con
  fader y el resto conserva su estado. `applyConfig()` también la detiene.
- `tick(nowMs)` actualiza fader/parpadeo/flash/secuencia sin bloquear y
  devuelve la máscara de canales con brillo > 0.
- Etapa de salida (`src/led_output`): convierte el brillo 0..100 % de los 8
  canales en salidas físicas según `cfg.ledMode`:
  - Directo: PWM por software en los 8 GPIO (GPTimer a 20 kHz, 100 pasos →
    200 Hz). La ISR `pwmIsr` (IRAM) calcula qué pines deben estar altos en
    cada tick y conmuta solo los que cambian mediante `GPIO.out_w1ts/w1tc`;
    los niveles se comparten bajo `portMUX_TYPE`. Respaldo digital ON/OFF si
    el timer no se pudiera crear. Salida activa a nivel alto (MOSFET/ULN2803).
  - WS2812B: tira de 8 LEDs en GPIO2 (un LED por canal, blanco fijo escalado
    por el brillo `nivel*255/100`), con Adafruit NeoPixel 1.16.0 (RMT en
    ESP32-C3). Solo se llama a `show()` cuando cambian los niveles.
  - Al cambiar de modo en caliente se apaga la salida anterior, se prepara la
    nueva y se fuerza el refresco completo con el estado actual de los canales.
  - Limitación conocida: como en la ISR DCC, `CONFIG_ARDUINO_ISR_IRAM` no está
    activo en la plataforma, por lo que el wrapper del timer reside en flash y
    queda enmascarado brevemente durante escrituras en flash (NVS/OTA); el PWM
    mantiene el último nivel durante ese intervalo.
- Entorno `bench`: `~/.platformio/penv/bin/pio run -e bench -t upload` carga
  una secuencia automática de verificación en placa (todos OFF, todos ON,
  canal 1..8 individualmente, todos BLINK). Solo para banco.

## 7. Recepción DCC (`src/dcc_manager`, `lib/ilum_commands`)

- Biblioteca: **NmraDcc** (mrrwa), fijada en `platformio.ini` al commit
  `15e8eb50a878` de master. Motivo: la versión del registro PlatformIO (2.0.17)
  es anterior, no ofrece `initEEPROM=false` ni `deInit()`, y no incluye la
  corrección de cabecera de flash para ESP-IDF 5.5. Elegido frente a un
  decodificador propio por ser una biblioteca consolidada con soporte ESP32
  (`ExternalInterruptHandler` con `IRAM_ATTR`, `micros()`, filtro de flancos).
- Configuración: `init(...)` con `FLAGS_DCC_ACCESSORY_DECODER |
  FLAGS_OUTPUT_ADDRESS_MODE` (direcciones de salida 1..2044, una por canal) e
  `initEEPROM=false`; los CVs viven en RAM mediante callbacks `notifyCV*`
  (no se usa EEPROM/NVS de la biblioteca). Sin filtro `FLAGS_MY_ADDRESS_ONLY`:
  el módulo comprueba si la dirección recibida pertenece a su rango.
- Entrada: GPIO4 (optoacoplador TLP2361 a 3,3 V; reposo alto, pulsos activos). `dcc.pin(...)` +
  `attachInterrupt(CHANGE)`. NmraDcc mide semibits de 35–82 µs (preámbulo) y
  bits completos de 82–146 µs (datos), con soporte de zero-bit stretching.
- Flujo de datos: `NmraDcc::process()` en `loop()` → callback
  `notifyDccAccTurnoutOutput(Addr, Direction, OutputPower)` →
  `commands::mapDccAccessory()` → `CommandQueue::push()` → main extrae en
  `loop()` y llama a `LightingManager::setCommand(..., Source::kDcc)`.
- Mapeo: dirección base (`dccBaseAddress`) = canal 1; canal i = base + i
  (i = 0..7, base+7 <= 2044). Bit de activación (`OutputPower`) 1 = ON,
  0 = OFF; `Direction` se ignora. Direcciones fuera de [base, base+7] se
  ignoran.
- Habilitar/deshabilitar: solo activo si `linkMode == kLinkModeDcc`; al pasar
  a modo ESP-NOW se llama a `deInit(false)` (se desengancha la ISR).
- Pérdida de señal: si pasan > 3000 ms sin tramas válidas se registra un
  aviso y se marca la señal como ausente; el estado de iluminación se mantiene
  (D7). Al volver se registra la restauración.
- Cola de comandos (`lib/ilum_commands/command_queue`): SPSC circular estática
  de 16 elementos con `std::atomic` release/acquire; un productor (DCC o
  ESP-NOW) y consumidor en `loop()`. Cola llena → comando descartado y
  contador `dccErrors`.
- Limitaciones conocidas: `CONFIG_ARDUINO_ISR_IRAM` no está activo en la
  plataforma, por lo que la ISR reside en flash y queda enmascarada durante
  operaciones de flash (p. ej. escritura NVS al guardar configuración); pueden
  perderse tramas DCC puntuales, que se recuperan con el siguiente preámbulo.
  La carga de CPU estimada de la ISR (~17 k IRQ/s máx., pocos µs cada una) es
  baja frente a 160 MHz.

## 8. Nodo hijo ESP-NOW en malla en estrella con nodo root (`src/espnow_manager`, `lib/ilum_espnow`)

- Solo activo si `linkMode == kLinkModeEspNow` (modos excluyentes). Este
  dispositivo es un **nodo hijo**; el nodo root distribuye los comandos a
  todos los hijos de la malla en estrella.
- Protocolo v2 (detalle completo en `docs/PROTOCOLO.md`): trama de 12 bytes
  `magic "IL"`, `version=2`, `type` (`0x01 SET_CHANNEL` root→hijos,
  `0x02 ANNOUNCE` hijo→root, `0x03 GET_INFO` root→hijos, `0x04 HEARTBEAT`
  hijo→root, `0x05 SET_BRIGHTNESS` root→hijos, `0x06 SEQ_CONTROL`
  root→hijos), `sequence`, `data[4]` y `crc16` (CCITT-FALSE sobre 10 bytes).
  - `SET_CHANNEL`: `data[0..1]` = ID global de canal, `data[2]` = acción
    (0=OFF, 1=ON, 2=BLINK), `data[3]` = override de fader (0 = el del canal,
    1..254 = code*100 ms, 255 = instantáneo).
  - `SET_BRIGHTNESS`: `data[0..1]` = ID global de canal, `data[2]` = brillo
    0..100 %, `data[3]` = override de fader.
  - `SEQ_CONTROL`: `data[0]` = operación (0 STOP, 1 START, 2 JUMP),
    `data[1]` = paso 0..9 (solo JUMP); actúa sobre la secuencia guardada en
    el nodo.
  - `ANNOUNCE` / `HEARTBEAT`: `data[0..1]` = `firstChannelId`,
    `data[2]` = nº de canales (8).
- Numeración: este nodo hijo controla los canales globales
  `firstChannelId .. firstChannelId+7`; canal local i = ID - firstChannelId.
  Los `SET_CHANNEL` para IDs de otros hijos se ignoran en silencio (permite
  difusión global desde el root).
- Autorización: solo se aceptan tramas cuya MAC origen sea `rootMac` (todos
  los canales del root están permitidos; sin lista de peers ni máscaras).
- Validación en `loop()` (no en el callback): tamaño → magic → versión → tipo
  → CRC → payload → MAC == rootMac → ID dentro del rango del hijo.
  Contadores: `espnowReceived`, `espnowRejected` (formato/CRC/cola llena/tipo
  no esperado), `espnowUnauthorized` (MAC distinta del root),
  `espnowAnnounces` y `espnowHeartbeats`. Logs de rechazo limitados a 1 cada 5 s.
- Registro en la malla (ANNOUNCE): se envía al root por unicast (peer
  registrado con `esp_now_add_peer`) al arrancar, al cambiar
  `rootMac`/`firstChannelId` y tras un `GET_INFO` del root.
- Estado vivo (HEARTBEAT): se envía al root cada 5 s
  (`kHeartbeatIntervalMs`) mientras el modo ESP-NOW está activo, con la
  numeración del hijo; el root puede detectar hijos caidos por ausencia de
  latidos.
- Callback `esp_now_recv_info_t` (IDF 5.x): solo copia MAC + hasta 16 bytes a
  un `SpscRing<RawFrame, 8>` estático (`lib/ilum_commands/spsc_ring.h`);
  `update()` drena, valida y encola `Command` en la `CommandQueue` compartida.
- Radio: si WiFi no está iniciado, `WiFi.mode(WIFI_STA)` sin conexión; en
  modo CONFIG se conserva el AP (`WIFI_AP_STA`) compartiendo el canal fijo
  `ilum::kRadioChannel` (1) + `esp_now_init()` + `esp_now_register_recv_cb()`.
  `stopReceiver()` no apaga WiFi si el AP sigue activo.
- Inactividad: tras 60 s sin mensajes válidos del root se registra un aviso y
  se conserva el estado de iluminación (D7); al volver la actividad se
  registra.
- Emisor de pruebas: `examples/espnow_sender/` (proyecto PlatformIO aparte,
  reutiliza `espnow_protocol.h` vía `lib_extra_dirs`). Simula el nodo root:
  muestra su MAC (para configurarla como `rootMac` en el nodo), recibe e
  imprime los `ANNOUNCE`/`HEARTBEAT` y envía por broadcast en canal 1 la
  secuencia SET_CHANNEL IDs 1..8 ON, SET_BRIGHTNESS (30 % con fader de 1 s,
  100 % instantáneo), BLINK + GET_INFO, SEQ_CONTROL (JUMP/START/STOP) y OFF.
  Compilar/cargar: `pio run -d examples/espnow_sender -t upload`.

## 9. Configuración web y modo CONFIG (`src/web_server`, `include/web_ui.h`)

- Se inicia solo en estado CONFIG (pulsador mantenido al arrancar). Punto de
  acceso: SSID `ILUM-XXXX` (4 últimos dígitos hex de la MAC eFuse), WPA2 con
  contraseña `ilum1234`, IP `192.168.4.1`, canal fijo `ilum::kRadioChannel`
  (1) (`WiFi.mode(WIFI_AP_STA)` para coexistir con ESP-NOW en el mismo canal).
- Interfaz: HTML+CSS+JS embebido en PROGMEM (`web_ui.h`), sin recursos
  externos ni Internet; diseño móvil; sondeo de `/api/status` cada 2 s.
  Muestra estado de los 8 LED (incluido el brillo real 0..100 %), prueba
  manual con deslizador de brillo 0..100 % y botones ON/OFF/BLINK, editor de
  la secuencia (hasta 10 pasos × 8 canales con acciones Apagado / Encendido /
  Flash TV / Flash fluorescente, añadir/quitar pasos) con controles Iniciar /
  Detener / Saltar a paso, estado de comunicaciones (modo de enlace,
  DCC/ESP-NOW, secuencia, contadores, anomalías, heap, eventos), selector de
  modo de enlace **excluyente**:
  - Modo DCC: solo dirección DCC base (los canales 1..8 muestran base..base+7).
  - Modo ESP-NOW (nodo hijo): MAC del nodo root e ID del primer canal que
    controla este nodo (los canales muestran IDs first..first+7; todos los
    canales del root permitidos). La UI explica que es un nodo hijo de la
    malla en estrella que se registra al arrancar y envía latidos.
  Por canal: comportamiento (fijo/parpadeo), periodo y tiempo de fader (ms).
  Además: selector de **control de LEDs** (directo con PWM / tira WS2812B en
  GPIO2), sección **Actualización de firmware (OTA)** con subida de
  `firmware.bin`, botones guardar, restaurar predeterminados y reiniciar.
- API (WebServer síncrono de arduino-esp32, atendido en `loop()`):
  - `GET /` página; `GET /api/status` JSON completo (LED con `bright`,
    comunicaciones, `sequence {running, step, stepCount}`, configuración
    `linkMode/ledMode/dccBaseAddress/firstChannelId/rootMac/channels
    {behavior, period, fade}/seqCount/seqSteps`, eventos).
  - `POST /api/test?ch=1..8&state=on|off|blink[&fade=ms]` prueba manual
    (`Source::kWeb`, no persiste).
  - `POST /api/test?ch=1..8&bright=0..100[&fade=ms]` fija el brillo del canal
    en caliente (`Source::kWeb`, no persiste; 0 apaga).
  - `POST /api/sequence?op=start|stop|jump&step=0..9` controla la secuencia
    aplicada en caliente (pruebas desde la web en modo CONFIG).
  - `POST /api/config` (form URL-encoded: `mode` 0/1, `ledmode` 0/1, `base`,
    `rootmac`, `firstchan`, `behN`, `perN`, `fadeN`, `seqcount` y
    `s<step>c<canal>` 0..3): parseo estricto, validación con
    `ilum::validate` (400 con motivo si falla), guardado en NVS y aplicación
    en caliente a DCC, ESP-NOW, Lighting y `led_output` (`applyConfig`),
    incluidos los cambios de modo de enlace y de control de LEDs. Si se omite
    `seqcount` se conserva la secuencia almacenada. `configSaves` solo cuenta
    escrituras efectivas.
  - `POST /api/ota` (multipart, campo de archivo `firmware`): actualización OTA
    por HTTP con `Update.h` sobre la partición OTA inactiva (partición por
    defecto: `ota_0`/`ota_1` de 0x140000 = 1280 KB). El callback de subida
    llama a `esp_task_wdt_reset()` en cada bloque (la subida bloquea `loop()`
    mientras dura; se pausa el sondeo de la web). Al terminar correctamente
    responde `{"ok":true,"reboot":true}` y se reinicia tras 800 ms. Una imagen
    inválida o incompleta se rechaza con error 500 y no cambia la partición de
    arranque. Durante la escritura en flash la ISR DCC queda enmascarada (se
    pierden tramas puntuales) y la recepción de comandos se pausa hasta el
    reinicio.
  - `POST /api/reset` restaura valores predeterminados (modo DCC, LEDs
    directos, base 1, fader 1000 ms, sin secuencia), guarda y aplica.
  - `POST /api/reboot` responde y reinicia tras 250 ms (sin `delay()`),
    saliendo del modo CONFIG.
- El servidor solo responde en modo CONFIG; en modo NORMAL no hay AP.
- La recepción DCC (ISR) y ESP-NOW (callback en tarea WiFi → anillo SPSC)
  siguen activas durante las peticiones web. Como limitación conocida, la
  escritura en NVS deshabilita la caché de flash unos milisegundos y puede
  perder tramas DCC puntuales (la ISR no está en IRAM).

## 10. Robustez y diagnóstico (H6)

- Watchdog: al final de `setup()` se llama a `enableLoopWDT()`, que suscribe la
  tarea de `loop()` al TWDT de ESP-IDF (configuracion de SDK: timeout 5 s,
  `CONFIG_ESP_TASK_WDT_PANIC=y`, tarea idle no monitorizada). El loopTask de
  Arduino alimenta el TWDT antes de cada `loop()`; un bloqueo > 5 s provoca
  reinicio por `TASK_WDT`, visible en la cabecera de arranque y en el evento
  `[APP] Arranque: reset ...`.
- Sin esperas bloqueantes: DCC y ESP-NOW solo encolan; el servidor web atiende
  una peticion por iteracion; el reinicio por web es diferido 250 ms.
- Metricas continuas (`diagnostics::Stats`): `loopIterations` y `loopMaxUs`
  (tiempo maximo entre entradas consecutivas de `loop()`), contadores de
  comunicacion y configuracion. `ESP.getMinFreeHeap()` da el minimo historico
  de heap. Todo visible en el latido serie (cada 5 s) y en `/api/status`/UI.
- Revision de concurrencia: ISR DCC solo mide flancos; ISR del timer de PWM
  (`pwmIsr`, 20 kHz) solo lee `g_pwmLevels` bajo `portMUX_TYPE` y escribe los
  registros GPIO; callback ESP-NOW (tarea WiFi) solo copia a `SpscRing`;
  `Diagnostics` y los manejadores web solo se ejecutan en `loop()`; ninguna
  estructura se comparte sin atomics/cola.
- Errores de comunicacion (D7): DCC sin tramas > 3 s y ESP-NOW sin mensajes
  > 60 s registran aviso y conservan el estado de iluminacion; al reanudarse
  se registra la recuperacion. Fallos de inicializacion de radio (WiFi/ESP-NOW)
  no apagan el AP de configuracion ni bloquean el resto de modulos.
- Procedimiento de validacion y prueba de larga duracion: `docs/VALIDACION.md`.

## 11. Herramientas

- Compilar: `~/.platformio/penv/bin/pio run -e esp32c3`
- Cargar: `~/.platformio/penv/bin/pio run -e esp32c3 -t upload`
- Monitor USB CDC: `~/.platformio/penv/bin/pio device monitor -b 115200`
- Pruebas host: `~/.platformio/penv/bin/pio test -e native`
- Secuencia de banco de LEDs: `~/.platformio/penv/bin/pio run -e bench -t upload`
- Modo CONFIG forzado (sin SW1): `~/.platformio/penv/bin/pio run -e configmode -t upload`
- Emisor ESP-NOW root simulado: `~/.platformio/penv/bin/pio run -d examples/espnow_sender -t upload`
- Base de compilación (IntelliSense): `~/.platformio/penv/bin/pio run -e esp32c3 -t compiledb`
