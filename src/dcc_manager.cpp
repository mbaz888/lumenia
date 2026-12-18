// ============================================================================
// dcc_manager.cpp - Implementacion de DCCManager sobre NmraDcc 2.0.17.
// ============================================================================

#include "dcc_manager.h"

#include <Arduino.h>
#include <NmraDcc.h>

#include "diagnostics.h"
#include "hardware.h"

namespace dcc_manager {

namespace {

constexpr uint8_t kManufacturerId = MAN_ID_DIY;
constexpr uint8_t kVersionId = 1;
constexpr uint16_t kCvCount = 256;

NmraDcc g_dcc;

ilum::ConfigData g_cfg{};
commands::CommandQueue* g_queue = nullptr;
bool g_started = false;
bool g_signalPresent = false;
bool g_everSeenSignal = false;
uint32_t g_lastPacketMs = 0;

// CVs en RAM: evita el uso de EEPROM/NVS de la biblioteca.
// Se acceden mediante las callbacks globales notifyCV* mas abajo.
uint8_t g_cvs[kCvCount] = {0};

}  // namespace

// --- Uso interno (invocado por las callbacks globales de NmraDcc) ----------

void handleAccessoryPacket(uint16_t address, bool activate) {
  if (!g_started || g_queue == nullptr) return;

  commands::Command cmd{};
  if (!commands::mapDccAccessory(g_cfg, address, activate, cmd)) {
    // Direccion no asignada o DCC deshabilitado: se ignora.
    return;
  }
  if (!g_queue->push(cmd)) {
    diagnostics::stats().dccErrors++;
  }
}

uint8_t cvValid(uint16_t cv, bool writable) {
  if (cv >= kCvCount) return 0;
  if (writable && (cv == 7 || cv == 8)) return 0;  // CV7/CV8 solo lectura
  return 1;
}

uint8_t cvRead(uint16_t cv) {
  if (cv >= kCvCount) return 0;
  return g_cvs[cv];
}

uint8_t cvWrite(uint16_t cv, uint8_t value) {
  if (cv >= kCvCount) return 0;
  g_cvs[cv] = value;
  return value;
}

// --- API publica -----------------------------------------------------------

namespace {

void startReceiver() {
  if (g_started) return;
  g_dcc.pin(digitalPinToInterrupt(hardware::kDccInputPin),
            hardware::kDccInputPin, 0);
  // initEEPROM=false + callbacks notifyCV* => sin EEPROM.
  g_dcc.init(kManufacturerId, kVersionId,
             FLAGS_DCC_ACCESSORY_DECODER | FLAGS_OUTPUT_ADDRESS_MODE, 0,
             false);
  g_started = true;
  g_signalPresent = false;
  g_everSeenSignal = false;
  g_lastPacketMs = 0;
  diagnostics::logf(diagnostics::Level::kInfo,
                    "[DCC] Recepcion iniciada (GPIO4, direcciones %u..%u)",
                    static_cast<unsigned>(g_cfg.dccBaseAddress),
                    static_cast<unsigned>(g_cfg.dccBaseAddress +
                                          ilum::kChannelCount - 1));
}

void stopReceiver() {
  if (!g_started) return;
  g_dcc.deInit(false);
  g_started = false;
  g_signalPresent = false;
  diagnostics::log(diagnostics::Level::kInfo, "[DCC] Recepcion DCC detenida");
}

}  // namespace

void begin(const ilum::ConfigData& cfg, commands::CommandQueue* queue) {
  g_cfg = cfg;
  g_queue = queue;
  for (uint16_t i = 0; i < kCvCount; ++i) g_cvs[i] = 0;

  if (cfg.linkMode == ilum::kLinkModeDcc) {
    startReceiver();
  } else {
    diagnostics::log(diagnostics::Level::kInfo,
                     "[DCC] Desactivado (modo de enlace ESP-NOW)");
  }
}

void applyConfig(const ilum::ConfigData& cfg) {
  g_cfg = cfg;
  const bool wantEnabled = cfg.linkMode == ilum::kLinkModeDcc;
  if (wantEnabled && !g_started) {
    startReceiver();
  } else if (!wantEnabled && g_started) {
    stopReceiver();
  }
}

void update(uint32_t nowMs) {
  if (!g_started) return;

  if (g_dcc.process() != 0) {
    diagnostics::stats().dccPackets++;
    g_lastPacketMs = nowMs;
    if (!g_signalPresent) {
      g_signalPresent = true;
      if (g_everSeenSignal) {
        diagnostics::log(diagnostics::Level::kInfo,
                         "[DCC] Senal DCC restaurada");
      } else {
        diagnostics::log(diagnostics::Level::kInfo,
                         "[DCC] Senal DCC detectada");
        g_everSeenSignal = true;
      }
    }
  }

  if (g_signalPresent &&
      (nowMs - g_lastPacketMs) > kSignalTimeoutMs) {
    g_signalPresent = false;
    diagnostics::logf(diagnostics::Level::kWarn,
                      "[DCC] Senal DCC perdida (sin tramas validas > %lu ms); "
                      "se mantiene el estado de iluminacion",
                      static_cast<unsigned long>(kSignalTimeoutMs));
  }
}

bool isEnabled() { return g_started; }

bool isSignalPresent() { return g_signalPresent; }

uint32_t lastPacketMs() { return g_lastPacketMs; }

}  // namespace dcc_manager

// ============================================================================
// Callbacks globales de NmraDcc (declaradas weak en NmraDcc.h).
// ============================================================================

void notifyDccAccTurnoutOutput(uint16_t Addr, uint8_t Direction,
                               uint8_t OutputPower) {
  (void)Direction;  // D8: el bit de activacion (OutputPower) = ON/OFF
  dcc_manager::handleAccessoryPacket(Addr, OutputPower != 0);
}

uint8_t notifyCVValid(uint16_t CV, uint8_t Writable) {
  return dcc_manager::cvValid(CV, Writable != 0);
}

uint8_t notifyCVRead(uint16_t CV) {
  return dcc_manager::cvRead(CV);
}

uint8_t notifyCVWrite(uint16_t CV, uint8_t Value) {
  return dcc_manager::cvWrite(CV, Value);
}
