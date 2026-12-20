// ============================================================================
// command.h - Comando de iluminacion normalizado entre comunicaciones y control
// ============================================================================

#pragma once

#include <cstdint>

#include <ilum_config.h>
#include <lighting_manager.h>

namespace commands {

// Valor de fadeMs: usar el fader configurado del canal.
constexpr uint16_t kUseChannelFadeMs = lighting::kUseChannelFadeMs;

enum class Kind : uint8_t {
  kChannelCommand = 0,  // ON / OFF / BLINK (action)
  kBrightness = 1,      // brillo 0..100 (brightness)
  kSequence = 2,        // control de secuencia (sequenceOp, sequenceStep)
};

enum class SequenceOp : uint8_t {
  kStop = 0,
  kStart = 1,
  kJump = 2,
};

struct Command {
  Kind kind = Kind::kChannelCommand;
  uint8_t channel = 0;                 // 0..7 = CN_LED1..CN_LED8
  lighting::Command action = lighting::Command::kOff;
  lighting::Source source = lighting::Source::kNone;
  uint8_t brightness = 0;              // 0..100 % (Kind::kBrightness)
  uint16_t fadeMs = kUseChannelFadeMs; // override de fader
  uint8_t sequenceOp = 0;              // SequenceOp (Kind::kSequence)
  uint8_t sequenceStep = 0;            // paso 0..9
};

// Codificacion de fade en el protocolo ESP-NOW (byte de override):
//   0        -> usar fader configurado del canal
//   1..254   -> fade = code * 100 ms
//   255      -> instantaneo (0 ms)
uint16_t fadeOverrideFromProtocol(uint8_t code);

// Modo DCC: traduce un paquete de accesorio basico (direccion de salida
// 1..2044, bit de activacion) al canal cuyo rango es
// [dccBaseAddress, dccBaseAddress + 7].
bool mapDccAccessory(const ilum::ConfigData& cfg, uint16_t address,
                     bool activate, Command& out);

// Modo ESP-NOW: traduce un ID global de canal (firstChannelId..+7) y una
// accion (0=OFF, 1=ON, 2=BLINK) al canal local correspondiente.
bool mapEspNowChannel(const ilum::ConfigData& cfg, uint16_t globalChannelId,
                      uint8_t actionRaw, uint8_t fadeCode, Command& out);

// Modo ESP-NOW: comando de brillo 0..100 para un canal global.
bool mapEspNowBrightness(const ilum::ConfigData& cfg,
                         uint16_t globalChannelId, uint8_t brightnessPercent,
                         uint8_t fadeCode, Command& out);

}  // namespace commands
