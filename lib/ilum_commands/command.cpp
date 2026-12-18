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

bool mapDccAccessory(const ilum::ConfigData& cfg, uint16_t address,
                     bool activate, Command& out) {
  if (cfg.linkMode != ilum::kLinkModeDcc) return false;
  if (address < cfg.dccBaseAddress) return false;

  const uint32_t offset = static_cast<uint32_t>(address - cfg.dccBaseAddress);
  if (offset >= ilum::kChannelCount) return false;

  out.channel = static_cast<uint8_t>(offset);
  out.action = activate ? lighting::Command::kOn : lighting::Command::kOff;
  out.source = lighting::Source::kDcc;
  return true;
}

bool mapEspNowChannel(const ilum::ConfigData& cfg, uint16_t globalChannelId,
                      uint8_t actionRaw, Command& out) {
  if (cfg.linkMode != ilum::kLinkModeEspNow) return false;
  if (actionRaw > static_cast<uint8_t>(lighting::Command::kBlink)) return false;
  if (globalChannelId < cfg.firstChannelId) return false;

  const uint32_t offset =
      static_cast<uint32_t>(globalChannelId - cfg.firstChannelId);
  if (offset >= ilum::kChannelCount) return false;

  out.channel = static_cast<uint8_t>(offset);
  out.action = static_cast<lighting::Command>(actionRaw);
  out.source = lighting::Source::kEspNow;
  return true;
}

}  // namespace commands
