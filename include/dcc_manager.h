// ============================================================================
// dcc_manager.h - Recepcion y decodificacion de ordenes DCC de accesorios
//
// Usa la biblioteca NmraDcc (soporte ESP32 nativo): la ISR solo mide
// flancos y NmraDcc::process() decodifica en loop(). Los paquetes de
// accesorio basicos (direccion de salida 1..2044, modo "output addressing")
// se traducen con commands::mapDccAccessory() usando la direccion DCC base
// (canal i = base + i, i = 0..7) y se encolan en la CommandQueue;
// LightingManager los consume en el bucle principal.
//
// Solo activo si cfg.linkMode == ilum::kLinkModeDcc (modos excluyentes).
// Los CVs se mantienen en RAM (notifyCVRead/Write) para no usar EEPROM.
// ============================================================================

#pragma once

#include <cstdint>

#include <ilum_config.h>

#include "command_queue.h"

namespace dcc_manager {

// Tiempo sin tramas validas para considerar perdida la senal DCC.
constexpr uint32_t kSignalTimeoutMs = 3000;

// Inicializa el modulo con la configuracion dada. Arranca la recepcion solo
// si cfg.linkMode == kLinkModeDcc. queue no puede ser nullptr.
void begin(const ilum::ConfigData& cfg, commands::CommandQueue* queue);

// Aplica una configuracion nueva en caliente (modo y direccion base).
void applyConfig(const ilum::ConfigData& cfg);

// Debe llamarse en cada iteracion de loop(): ejecuta NmraDcc::process(),
// actualiza contadores y detecta perdida/recuperacion de senal.
void update(uint32_t nowMs);

bool isEnabled();
bool isSignalPresent();
uint32_t lastPacketMs();

// --- Uso interno (callbacks globales de NmraDcc) ---------------------------
void handleAccessoryPacket(uint16_t address, bool activate);
uint8_t cvValid(uint16_t cv, bool writable);
uint8_t cvRead(uint16_t cv);
uint8_t cvWrite(uint16_t cv, uint8_t value);

}  // namespace dcc_manager
