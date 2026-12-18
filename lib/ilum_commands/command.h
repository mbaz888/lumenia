// ============================================================================
// command.h - Comando de iluminacion normalizado entre comunicaciones y control
// ============================================================================

#pragma once

#include <cstdint>

#include <ilum_config.h>
#include <lighting_manager.h>

namespace commands {

struct Command {
  uint8_t channel;                // 0..7 = CN_LED1..CN_LED8
  lighting::Command action;
  lighting::Source source;
};

// Modo DCC: traduce un paquete de accesorio basico (direccion de salida
// 1..2044, bit de activacion) al canal cuyo rango es
// [dccBaseAddress, dccBaseAddress + 7].
// Devuelve false si el modo activo no es DCC o la direccion no es de este nodo.
bool mapDccAccessory(const ilum::ConfigData& cfg, uint16_t address,
                     bool activate, Command& out);

// Modo ESP-NOW: traduce un ID global de canal (firstChannelId..+7) y una
// accion del protocolo (0=OFF, 1=ON, 2=BLINK) al canal local correspondiente.
// Devuelve false si el modo activo no es ESP-NOW, el ID esta fuera del rango
// del nodo o la accion es invalida.
bool mapEspNowChannel(const ilum::ConfigData& cfg, uint16_t globalChannelId,
                      uint8_t actionRaw, Command& out);

}  // namespace commands
