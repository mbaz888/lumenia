# Validación en placa — Iluminación de edificios (ESP32-C3 SuperMini)

Procedimiento para las fases de integración (H6) y validación (Fase 6 / H7).
Marcar cada prueba como OK / FALLO con observaciones.

## Material y preparación

- ESP32-C3 SuperMini con el esquemático actualizado (optoacoplador **TLP2361**
  a 3,3 V en la entrada DCC).
- Fuente 12 V en `CN_12V`, central DCC en `CN_DCC`, LEDs en `CN_LED1..8`.
- Cable USB-C (consola USB CDC a 115200 baudios, GPIO18/19).
- Emisor de pruebas: segundo ESP32 con `examples/espnow_sender/` o el
  dispositivo de control real de la maqueta.
- Comandos (desde `control_ESP32C3/`):

```bash
# Firmware de produccion
~/.platformio/penv/bin/pio run -e esp32c3 -t upload
~/.platformio/penv/bin/pio device monitor -b 115200

# Modo configuracion forzado sin pulsador SW1 (solo pruebas)
~/.platformio/penv/bin/pio run -e configmode -t upload

# Secuencia de banco de LED (solo banco, sin DCC)
~/.platformio/penv/bin/pio run -e bench -t upload

# Emisor ESP-NOW de pruebas (segundo ESP32)
~/.platformio/penv/bin/pio run -d examples/espnow_sender -t upload
~/.platformio/penv/bin/pio device monitor -d examples/espnow_sender -b 115200
```

## 1. Arranque y hardware (H0–H2)

- [ ] **T1. Arranque normal**: sin pulsar SW1, la cabecera serie muestra
  modelo, MAC, reset `POWERON`, evento `[APP] Arranque` y `[FSM] INIT -> NORMAL`.
  Latido cada 5 s con `loopMax` bajo (~miles de µs).
- [ ] **T2. Salida de LEDs (banco)**: con `env:bench`, verificar todos ON,
  canal 1..8 individualmente en orden **CN_LED1..CN_LED8** (valida D1: LED entre
  +5 V y pin 1, y D2: cruce de pares compensado) y todos parpadeando a 1 Hz de
  forma simultánea sin bloqueo. Comprobar que el LED indicador rojo (GPIO0)
  permanece apagado.
- [ ] **T3. Pulsador de configuración**: mantener SW1 al energizar → evento
  `[FSM] INIT -> CONFIG` y arranque del AP (ver T7). Con pulsación breve/no
  pulsado → `NORMAL`.

## 2. DCC (H3)

- [ ] **T4. Forma de onda**: osciloscopio en GPIO4 con central DCC activa;
  flancos limpios 3,3 V compatibles con semibits de ~58 µs (bit 1) y ≥100 µs
  (bit 0). Sin señal DCC: nivel estable en reposo. (Verifica el TLP2361.)
- [ ] **T5. Comandos por direccion base**: en modo DCC con base 1 (canal i =
  direccion i), enviar accesorio ON/OFF de las direcciones 1..8 y comprobar
  que cada una enciende/apaga su canal (CN_LED1..8). Cambiar la base (p. ej.
  100) y verificar direcciones 100..107; direcciones fuera del rango se ignoran.
  Evento `[CMD] canal N -> ON/OFF (DCC)`. Contadores `dcc` avanzan y la senal
  pasa a `ON`.
- [ ] **T6. Comportamiento parpadeo**: configurar un canal con comportamiento
  Parpadeo (periodo 1000 ms) y enviar ON por DCC; debe parpadear. OFF lo apaga.
- [ ] **T7. Perdida de senal DCC**: cortar la central > 3 s → evento
  `[DCC] Senal DCC perdida ...`; los LED conservan su estado. Al volver, evento
  `[DCC] Senal DCC restaurada` y los comandos vuelven a responder.
- [ ] **T8. Cambio de modo a ESP-NOW**: en modo config seleccionar "Modo
  ESP-NOW (nodo root)", guardar; el latido pasa a `dcc: OFF` y ESP-NOW queda
  activo (`espnow: ESPERA` o `ACTIVO`). Volver a "Modo DCC" y guardar: ESP-NOW
  se detiene y DCC vuelve a responder, sin reiniciar.

## 3. ESP-NOW nodo hijo en malla con root (H4 + protocolo v2)

- [ ] **T9. Registro en la malla y latido**: cargar `examples/espnow_sender/`
  (simula el nodo root), anotar su MAC y su canal (1). En la web del nodo hijo:
  seleccionar "Modo ESP-NOW (nodo hijo)", escribir esa MAC en "MAC del nodo
  root", indicar "ID del primer canal" (p. ej. 1), guardar. El emisor debe
  imprimir `ANNOUNCE (registro) de <MAC>: firstChannelId=1 count=8` y despues
  `HEARTBEAT (latido) de <MAC> ...` cada 5 s; el latido del nodo muestra
  `espnow: ACTIVO` con `rx`, anuncios y latidos crecientes. Al reiniciar el
  nodo, vuelve a registrarse (ANNOUNCE) automaticamente.
- [ ] **T10. Comando valido**: el emisor (root simulado) envia SET_CHANNEL ON
  IDs 1..8, BLINK IDs 1..8 + GET_INFO, y OFF IDs 1..8; comprobar que cada ID
  global actua sobre el canal local correspondiente (ID = first + canal - 1).
- [ ] **T11. Rechazos**: con un emisor cuya MAC no sea la del root verificar
  que no cambia ningun LED y `unauth` crece. Alterar un byte (CRC malo) o el
  tipo de trama: `rej` crece y no hay cambios. Avisos `[ESPNOW] rechazada (...)`
  con limitacion de frecuencia.
- [ ] **T12. Numeracion / otros IDs**: configurar `firstChannelId = 9` y
  guardar; el nodo envia ANNOUNCE con first=9, sus HEARTBEAT llevan first=9 y
  actua con IDs 9..16; SET_CHANNEL a IDs 1..8 (de otro hijo) se ignora en
  silencio. GET_INFO del root provoca un ANNOUNCE inmediato.
- [ ] **T13. Inactividad**: tras 60 s sin mensajes validos del root, aviso
  `[ESPNOW] sin mensajes > 60000 ms; estado conservado`; los LED mantienen su
  estado y los comandos vuelven a funcionar al reanudar el envio.
- [ ] **T14. Exclusion DCC/ESP-NOW**: en modo ESP-NOW, los comandos DCC se
  ignoran (`dcc: OFF`); en modo DCC, las tramas ESP-NOW no se reciben
  (`espnow: OFF`). El cambio de modo en caliente desde la web funciona sin
  reinicio.
- [ ] **T15. Web + ESP-NOW**: en modo CONFIG con modo ESP-NOW activo, el AP
  compartido en el canal 1 convive con la recepcion ESP-NOW (comandos del root
  siguen actuando mientras se usa la web).

## 4. Modo configuracion y web (H5)

- [ ] **T16. AP y pagina**: mantener SW1 al energizar; conectar movil al AP
  `ILUM-XXXX` (clave `ilum1234`); abrir `http://192.168.4.1`; la pagina carga
  en < 3 s y el indicador muestra "Conectado".
- [ ] **T17. Estado y prueba manual**: la tarjeta de cada canal refleja su
  estado; botones Encender/Apagar/Parpadeo actuan sobre CN_LED correspondiente.
- [ ] **T18. Guardar configuracion**: cambiar modo (DCC/ESP-NOW), base DCC,
  MAC root, primer canal, comportamiento y periodo; Guardar → mensaje OK, sin
  errores; validar campos invalidos (p. ej. base 0/2038, periodo 50, MAC mal
  formada, primer canal 0, MAC root vacia en modo ESP-NOW) → error 400
  mostrado en la UI sin cambiar la configuracion activa. Los campos mostrados
  cambian segun el modo seleccionado.
- [ ] **T19. Persistencia**: tras guardar, reiniciar (boton "Reiniciar
  dispositivo" o corte de alimentacion). En el siguiente arranque el evento
  `[CFG] Configuracion v2 cargada de NVS (modo ...)` y los valores se
  mantienen.
- [ ] **T20. Restaurar predeterminados**: boton Restaurar → vuelve a modo DCC,
  base 1 (direcciones 1..8), primer canal 1, sin MAC root, periodo 1000 ms,
  comportamiento fijo; persiste tras reinicio.
- [ ] **T21. No interferencia**: mientras la pagina este abierta (sondeo cada
  2 s) y se navegue por la UI en modo CONFIG, los comandos DCC y ESP-NOW siguen
  actuando sobre los LED. `loopMax` debe permanecer acotado (< 200 ms).
- [ ] **T22. Salir de CONFIG**: Reiniciar dispositivo → arranque normal sin AP
  (el AP desaparece) y con DCC/ESP-NOW operativos.
- [ ] **T23. Config corrupta**: (opcional, requiere manipular NVS) al detectar
  CRC/validacion invalida: evento `[CFG] Configuracion en NVS invalida (...)`
  → `INIT -> RECOVERY` → `RECOVERY -> NORMAL` con valores por defecto.

## 5. Control de LEDs WS2812B y OTA (config v3)

- [ ] **T27. Migracion de configuracion**: al flashear la version v3 sobre una
  NVS con config v2 aparece `[CFG] Configuracion en NVS invalida (...)` y se
  cargan los valores por defecto v3 (LEDs directos, modo DCC). Pulsar Guardar
  o Restaurar en la web persiste la v3; tras reiniciar aparece
  `[CFG] Configuracion v3 cargada de NVS (modo DCC)`.
- [ ] **T28. Modo WS2812B**: en la web seleccionar "Tira WS2812B (8 LEDs en
  GPIO1)" y guardar. Log `[LED] Salida WS2812B activa (GPIO1, 8 LEDs)`. Las
  salidas MOSFET directas (CN_LED1..8) deben quedar apagadas. Con la tira
  conectada en GPIO1 (DIN), VIN a +5 V y GND comun: probar ON/OFF/BLINK de
  cada canal; el LED i de la tira se enciende en blanco y parpadea con el
  comportamiento configurado. Los 8 LEDs parpadean simultaneamente sin bloqueo.
- [ ] **T29. Cambio en caliente de modo de LEDs**: con canales encendidos,
  volver a "LEDs directos" y guardar: la tira se apaga (log `[LED] Salida
  directa activa (8 GPIO)`) y las salidas directas reflejan el estado actual.
  Volver a WS2812B sin reiniciar.
- [ ] **T30. WS2812B con DCC/ESP-NOW**: en modo WS2812B verificar que los
  comandos del modo de enlace activo (DCC o ESP-NOW) encienden/apagan/parpadean
  los LEDs de la tira.
- [ ] **T31. OTA valida**: compilar (`pio run -e esp32c3`), entrar en modo
  CONFIG, abrir la web, seleccionar `.pio/build/esp32c3/firmware.bin` en
  "Actualización de firmware (OTA)" y pulsar "Actualizar firmware". Deben
  aparecer los logs `[OTA] Subida de firmware iniciada`, `[OTA] Firmware
  instalado (<bytes> bytes)` y `[WEB] Reinicio solicitado desde la web`; el
  dispositivo reinicia con el firmware nuevo y con la configuracion NVS intacta.
  (Con el entorno `configmode` vuelve a arrancar en CONFIG; con `esp32c3`
  vuelve a NORMAL o CONFIG segun SW1.)
- [ ] **T32. OTA invalida**: subir un archivo que no sea una imagen de
  aplicacion (p. ej. un texto renombrado a .bin) → error 500 en la web, log
  `[OTA] Actualizacion fallida (...)`; tras reiniciar manualmente sigue
  arrancando el firmware anterior.

## 6. Integracion y larga duracion (H6)

- [ ] **T24. Simultaneidad**: con DCC, ESP-NOW y web activos a la vez, dejar
  la placa funcionando 24–72 h (alimentacion real de la maqueta). Durante la
  prueba: enviar comandos DCC y ESP-NOW periodicamente y abrir sesiones web
  breves en modo CONFIG (guardar configuracion, probar LED).
- [ ] **T25. Criterios de aceptacion de T24**:
  - Sin reinicios: motivo de reset esperado solo `POWERON`/`SOFTWARE`/
    `EXTERNAL`; nunca `TASK_WDT`/`PANIC`/`BROWNOUT`.
  - Heap libre estable: `minHeap` sin caida progresiva entre latidos; sin
    diferencias significativas tras abrir/cerrar la web.
  - `loopMax` acotado (< 200 ms incluso durante peticiones web); latido cada
    5 s puntual.
  - Contadores coherentes: `dccPackets` crece con la central activa,
    `dccErrors` no crece en regimen normal, `espnowReceived` coincide con los
    envios del emisor, `rejected/unauthorized` solo por pruebas negativas.
  - Los 8 LED mantienen su estado y responden tras la prueba.
- [ ] **T26. Watchdog (opcional)**: verificar que la placa reinicia si el loop
  se bloquea (no debe ocurrir en operacion normal; reservado a depuracion).

## Resultado

| Prueba | Estado | Observaciones |
|--------|--------|---------------|
| T1..T3 | pendiente | |
| T4..T8 | pendiente | |
| T9..T15 | pendiente | |
| T16..T23 | pendiente | |
| T24..T26 | pendiente | |
| T27..T32 | pendiente | |
