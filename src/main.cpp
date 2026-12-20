// ============================================================================
// LumenVia - Iluminacion ferroviaria - firmware ESP32-C3 SuperMini
// DCC + ESP-NOW (malla en estrella) + LEDs directos/WS2812B + web + OTA.
//
// main solo inicializa los modulos y coordina la maquina de estados y el
// bucle principal:
//   NORMAL -> funcionamiento habitual (DCC + ESP-NOW)
//   CONFIG -> AP WiFi + servidor web (pulsador mantenido al arrancar)
// ============================================================================

#include <Arduino.h>
#include <esp_system.h>

#include "app_fsm.h"
#include "command_queue.h"
#include "config_manager.h"
#include "dcc_manager.h"
#include "diagnostics.h"
#include "espnow_manager.h"
#include "hardware.h"
#include "led_output.h"
#include "lighting_manager.h"
#include "web_server.h"

#if defined(LIGHTING_BENCH_TEST)
#include "bench_test.h"
#endif

namespace {

constexpr uint32_t kHeartbeatIntervalMs = 5000;

AppFsm g_fsm;
lighting::LightingManager g_lighting;
commands::CommandQueue g_commands;
uint32_t g_lastHeartbeatMs = 0;
uint32_t g_loopLastUs = 0;
bool g_loopTimingStarted = false;

// Extrae todos los comandos pendientes de las fuentes de comunicaciones y los
// aplica al LightingManager en el contexto de loop().
void dispatchPendingCommands(uint32_t nowMs) {
  commands::Command cmd{};
  uint8_t guard = 0;
  while (guard < commands::CommandQueue::kCapacity && g_commands.pop(cmd)) {
    ++guard;
    switch (cmd.kind) {
      case commands::Kind::kChannelCommand: {
        const bool changed = g_lighting.command(cmd.channel) != cmd.action;
        g_lighting.setCommand(cmd.channel, cmd.action, cmd.source, nowMs,
                              cmd.fadeMs);
        if (changed) {
          diagnostics::logf(diagnostics::Level::kInfo,
                            "[CMD] canal %u -> %s (%s)",
                            static_cast<unsigned>(cmd.channel + 1),
                            lighting::commandName(cmd.action),
                            lighting::sourceName(cmd.source));
        }
        break;
      }

      case commands::Kind::kBrightness:
        g_lighting.setBrightness(cmd.channel, cmd.brightness, cmd.source,
                                 nowMs, cmd.fadeMs);
        break;

      case commands::Kind::kSequence: {
        if (cmd.sequenceOp ==
            static_cast<uint8_t>(commands::SequenceOp::kStop)) {
          g_lighting.stopSequence(nowMs);
          diagnostics::log(diagnostics::Level::kInfo,
                           "[CMD] secuencia detenida");
        } else if (cmd.sequenceOp ==
                   static_cast<uint8_t>(commands::SequenceOp::kStart)) {
          if (g_lighting.startSequence(nowMs)) {
            diagnostics::logf(diagnostics::Level::kInfo,
                              "[CMD] secuencia iniciada (%u pasos)",
                              static_cast<unsigned>(
                                  g_lighting.sequenceStepCount()));
          }
        } else if (cmd.sequenceOp ==
                   static_cast<uint8_t>(commands::SequenceOp::kJump)) {
          if (g_lighting.jumpSequenceStep(cmd.sequenceStep, nowMs)) {
            diagnostics::logf(diagnostics::Level::kInfo,
                              "[CMD] secuencia -> paso %u",
                              static_cast<unsigned>(cmd.sequenceStep + 1));
          }
        }
        break;
      }
    }
  }
}

// Calcula el brillo de salida de los 8 canales y lo traslada a led_output.
void applyLightingLevels(uint32_t nowMs) {
  g_lighting.tick(nowMs);
  uint8_t levels[hardware::kChannelCount];
  for (uint8_t i = 0; i < hardware::kChannelCount; ++i) {
    levels[i] = g_lighting.outputBrightness(i);
  }
  led_output::applyLevels(levels);
}

// Devuelve una etiqueta legible para el motivo de reinicio.
const char* resetReasonToString(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON:   return "POWERON";
    case ESP_RST_EXT:       return "EXTERNAL";
    case ESP_RST_SW:        return "SOFTWARE";
    case ESP_RST_PANIC:     return "PANIC";
    case ESP_RST_INT_WDT:   return "INT_WDT";
    case ESP_RST_TASK_WDT:  return "TASK_WDT";
    case ESP_RST_WDT:       return "WDT";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    case ESP_RST_BROWNOUT:   return "BROWNOUT";
    case ESP_RST_SDIO:       return "SDIO";
    case ESP_RST_USB:        return "USB";
    case ESP_RST_JTAG:       return "JTAG";
    case ESP_RST_EFUSE:      return "EFUSE";
    case ESP_RST_PWR_GLITCH: return "PWR_GLITCH";
    case ESP_RST_CPU_LOCKUP: return "CPU_LOCKUP";
    default:                 return "UNKNOWN";
  }
}

void logBootBanner() {
  const uint64_t mac = ESP.getEfuseMac();

  Serial.println();
  Serial.println(F("=================================================="));
  Serial.println(F(" LumenVia - Iluminacion ferroviaria (ESP32-C3)"));
  Serial.println(F(" DCC | ESP-NOW | Web | WS2812B | OTA"));
  Serial.println(F("=================================================="));
  Serial.printf("Modelo       : %s rev %d\n", ESP.getChipModel(),
                ESP.getChipRevision());
  Serial.printf("CPU          : %u MHz\n",
                static_cast<unsigned>(ESP.getCpuFreqMHz()));
  Serial.printf("Flash        : %u bytes\n",
                static_cast<unsigned>(ESP.getFlashChipSize()));
  Serial.printf("SDK          : %s\n", ESP.getSdkVersion());
  Serial.printf("MAC eFuse    : %02X:%02X:%02X:%02X:%02X:%02X\n",
                static_cast<unsigned>((mac >> 40) & 0xFF),
                static_cast<unsigned>((mac >> 32) & 0xFF),
                static_cast<unsigned>((mac >> 24) & 0xFF),
                static_cast<unsigned>((mac >> 16) & 0xFF),
                static_cast<unsigned>((mac >> 8) & 0xFF),
                static_cast<unsigned>(mac & 0xFF));
  Serial.printf("Reset reason : %s\n", resetReasonToString(esp_reset_reason()));
  Serial.printf("Heap libre   : %u bytes\n",
                static_cast<unsigned>(ESP.getFreeHeap()));
  Serial.println(F("--------------------------------------------------"));
}

// La mascara de salidas del LightingManager se aplica a traves de led_output,
// que selecciona la salida fisica (LEDs directos por GPIO o tira WS2812B).

// Carga la configuracion y registra el resultado en diagnostico.
// Devuelve true si la configuracion almacenada era invalida (requiere
// recuperacion).
bool loadConfigurationWithDiagnostics() {
  const config_manager::LoadResult result = config_manager::load();
  const ilum::ConfigData& cfg = config_manager::data();

  switch (result) {
    case config_manager::LoadResult::kLoaded:
      diagnostics::logf(diagnostics::Level::kInfo,
                        "[CFG] Configuracion v%u cargada de NVS (modo %s)",
                        static_cast<unsigned>(cfg.version),
                        (cfg.linkMode == ilum::kLinkModeDcc) ? "DCC"
                                                             : "ESP-NOW");
      return false;

    case config_manager::LoadResult::kFirstBoot:
      diagnostics::log(diagnostics::Level::kInfo,
                       "[CFG] Primer arranque: usando valores predeterminados");
      // Persistimos los defaults una sola vez para que los siguientes
      // arranques validen el camino completo NVS -> validacion -> RAM.
      if (config_manager::save()) {
        diagnostics::stats().configSaves++;
        diagnostics::log(diagnostics::Level::kInfo,
                         "[CFG] Valores predeterminados guardados en NVS");
      } else {
        diagnostics::log(diagnostics::Level::kError,
                         "[CFG] No se pudieron guardar los valores "
                         "predeterminados en NVS");
      }
      return false;

    case config_manager::LoadResult::kInvalid:
      diagnostics::stats().configLoadErrors++;
      diagnostics::logf(diagnostics::Level::kError,
                        "[CFG] Configuracion en NVS invalida (%s): usando "
                        "valores predeterminados",
                        ilum::validationErrorName(
                            config_manager::lastValidationError()));
      return true;
  }
  return false;
}

void printHeartbeat() {
  const diagnostics::Stats& st = diagnostics::stats();
  const char* dccState = "OFF";
  if (dcc_manager::isEnabled()) {
    dccState = dcc_manager::isSignalPresent() ? "ON" : "SIN_SENAL";
  }
  const char* espnowState = "OFF";
  if (espnow_manager::isEnabled()) {
    espnowState = espnow_manager::isActivityPresent() ? "ACTIVO" : "ESPERA";
  }
  Serial.printf("[%lu ms] latido | %s | dcc: %s (pkts %lu err %lu) | "
                "espnow: %s (rx %lu rej %lu unauth %lu) | "
                "heap %u (min %u) B | loopMax %lu us\n",
                static_cast<unsigned long>(millis()), appStateName(g_fsm.state()),
                dccState, static_cast<unsigned long>(st.dccPackets),
                static_cast<unsigned long>(st.dccErrors), espnowState,
                static_cast<unsigned long>(st.espnowReceived),
                static_cast<unsigned long>(st.espnowRejected),
                static_cast<unsigned long>(st.espnowUnauthorized),
                static_cast<unsigned>(ESP.getFreeHeap()),
                static_cast<unsigned>(ESP.getMinFreeHeap()),
                static_cast<unsigned long>(st.loopMaxUs));
}

}  // namespace

void setup() {
  // USB CDC: no se espera a que el host abra el puerto (evita bloqueos).
  Serial.begin(115200);

  // Primero los GPIO en estado seguro: salidas LED apagadas.
  hardware::begin();

  diagnostics::begin();
  logBootBanner();
  diagnostics::logf(diagnostics::Level::kInfo,
                    "[APP] Arranque: reset %s, heap %u B",
                    resetReasonToString(esp_reset_reason()),
                    static_cast<unsigned>(ESP.getFreeHeap()));

  const bool configWasInvalid = loadConfigurationWithDiagnostics();
#if defined(FORCE_CONFIG_MODE)
  // Entorno de desarrollo "configmode": fuerza CONFIG sin pulsador SW1.
  const bool configRequested = true;
#else
  const bool configRequested = hardware::detectConfigButtonAtBoot();
#endif

  // Control de iluminacion: arranca con todos los canales apagados.
  g_lighting.begin(config_manager::data(), millis());
  led_output::begin(config_manager::data());
  applyLightingLevels(millis());

  // Transiciones iniciales de la maquina de estados.
  if (configRequested) {
    g_fsm.transitionTo(AppState::kConfig);
    diagnostics::log(diagnostics::Level::kInfo,
                     "[APP] Modo CONFIGURACION solicitado con el pulsador");
    // El AP debe iniciarse antes que ESP-NOW para compartir modo WiFi/canal.
    web_server::begin(config_manager::data(), g_lighting, millis());
  } else if (configWasInvalid) {
    g_fsm.transitionTo(AppState::kRecovery);
  } else {
    g_fsm.transitionTo(AppState::kNormal);
  }

  // Recepcion DCC y ESP-NOW: encolan comandos; se aplican en loop().
  dcc_manager::begin(config_manager::data(), &g_commands);
  espnow_manager::begin(config_manager::data(), &g_commands);

#if defined(LIGHTING_BENCH_TEST)
  bench_test::begin(g_lighting, millis());
#endif

  diagnostics::dumpToSerial();

  // Watchdog de tarea (TWDT, timeout 5 s, panic): el loopTask de Arduino lo
  // alimenta antes de cada loop(); si loop() se bloquea, se reinicia la placa.
  // Se suscribe al final de setup para no vigilar la inicializacion.
  enableLoopWDT();
  diagnostics::log(diagnostics::Level::kInfo,
                   "[APP] Watchdog TWDT activado (timeout 5 s)");

  g_lastHeartbeatMs = millis();
  g_loopLastUs = micros();
  g_loopTimingStarted = false;
}

void loop() {
  const uint32_t now = millis();

  // Metrica de latencia: tiempo entre entradas consecutivas de loop().
  const uint32_t nowUs = micros();
  diagnostics::Stats& stats = diagnostics::stats();
  if (g_loopTimingStarted) {
    const uint32_t elapsedUs = nowUs - g_loopLastUs;
    stats.loopIterations++;
    if (elapsedUs > stats.loopMaxUs) stats.loopMaxUs = elapsedUs;
  }
  g_loopLastUs = nowUs;
  g_loopTimingStarted = true;

  // Recepcion y decodificacion DCC + tramas ESP-NOW (no bloqueante).
  dcc_manager::update(now);
  espnow_manager::update(now);
  dispatchPendingCommands(now);

  // Control de iluminacion no bloqueante (brillo, fader, parpadeo, secuencia).
#if defined(LIGHTING_BENCH_TEST)
  bench_test::tick(g_lighting, now);
#endif
  applyLightingLevels(now);

  // Estado RECOVERY: los valores predeterminados ya estan en RAM; se
  // registra la recuperacion y se pasa a funcionamiento normal.
  if (g_fsm.state() == AppState::kRecovery) {
    diagnostics::log(diagnostics::Level::kWarn,
                     "[APP] Recuperacion completada: valores predeterminados "
                     "activos (no persistidos)");
    g_fsm.transitionTo(AppState::kNormal);
  }

  // Modo CONFIG: atender peticiones del servidor web (no bloqueante;
  // DCC y ESP-NOW siguen activos gracias a la ISR y a sus colas).
  if (g_fsm.state() == AppState::kConfig) {
    web_server::update(now);
  }

  if (now - g_lastHeartbeatMs >= kHeartbeatIntervalMs) {
    g_lastHeartbeatMs = now;
    printHeartbeat();
  }
}
