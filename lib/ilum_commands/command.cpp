// ============================================================================
// command.cpp - Implementacion del mapeo de DCC y ESP-NOW a comandos.
// ============================================================================

#include "command.h"

static_assert(static_cast<uint8_t>(lighting::Command::kOff) == 0,
              "Accion OFF del protocolo debe coincidir con lighting::Command");
static_assert(static_cast<uint8_t>(lighting::Command::kOn) == 1,
              "Accion ON del protocolo debe coincidir con lighting::Command");
static_assert(static_cast<uint8_t>(lighting::Command::kBlink) == 2,
              "Accion BLINK del protocolo debe coincidir con lighting::Command");

namespace commands {

namespace {

// Busca el canal local asociado a un ID global en modo ESP-NOW.
bool localChannelForGlobalId(const ilum::ConfigData& cfg,
                             uint16_t globalChannelId, uint8_t& channel) {
  if (globalChannelId < cfg.firstChannelId) return false;
  const uint32_t offset =
      static_cast<uint32_t>(globalChannelId - cfg.firstChannelId);
  if (offset >= ilum::kChannelCount) return false;
  channel = static_cast<uint8_t>(offset);
  return true;
}

}  // namespace

uint16_t fadeOverrideFromProtocol(uint8_t code) {
  if (code == 0) return kUseChannelFadeMs;
  if (code == 0xFF) return 0;
  return static_cast<uint16_t>(code) * 100u;
}

bool mapDccAccessory(const ilum::ConfigData& cfg, uint16_t address,
                     bool activate, Command& out) {
  if (cfg.linkMode != ilum::kLinkModeDcc) return false;
  if (address < cfg.dccBaseAddress) return false;

  const uint32_t offset = static_cast<uint32_t>(address - cfg.dccBaseAddress);
  if (offset >= ilum::kChannelCount) return false;

  out = Command{};
  out.kind = Kind::kChannelCommand;
  out.channel = static_cast<uint8_t>(offset);
  out.action = activate ? lighting::Command::kOn : lighting::Command::kOff;
  out.source = lighting::Source::kDcc;
  out.fadeMs = kUseChannelFadeMs;
  return true;
}

bool mapEspNowChannel(const ilum::ConfigData& cfg, uint16_t globalChannelId,
                      uint8_t actionRaw, uint8_t fadeCode, Command& out) {
  if (cfg.linkMode != ilum::kLinkModeEspNow) return false;
  if (actionRaw > static_cast<uint8_t>(lighting::Command::kBlink)) return false;

  uint8_t channel = 0;
  if (!localChannelForGlobalId(cfg, globalChannelId, channel)) return false;

  out = Command{};
  out.kind = Kind::kChannelCommand;
  out.channel = channel;
  out.action = static_cast<lighting::Command>(actionRaw);
  out.source = lighting::Source::kEspNow;
  out.fadeMs = fadeOverrideFromProtocol(fadeCode);
  return true;
}

bool mapEspNowBrightness(const ilum::ConfigData& cfg,
                         uint16_t globalChannelId, uint8_t brightnessPercent,
                         uint8_t fadeCode, Command& out) {
  if (cfg.linkMode != ilum::kLinkModeEspNow) return false;
  if (brightnessPercent > 100) return false;

  uint8_t channel = 0;
  if (!localChannelForGlobalId(cfg, globalChannelId, channel)) return false;

  out = Command{};
  out.kind = Kind::kBrightness;
  out.channel = channel;
  out.source = lighting::Source::kEspNow;
  out.brightness = brightnessPercent;
  out.fadeMs = fadeOverrideFromProtocol(fadeCode);
  return true;
}

}  // namespace commands
