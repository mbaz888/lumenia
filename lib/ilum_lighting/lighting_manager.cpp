// ============================================================================
// lighting_manager.cpp - Implementacion del control de iluminacion.
// ============================================================================

#include "lighting_manager.h"

namespace lighting {

namespace {

// Periodo minimo defensivo (la configuracion valida >= 100 ms).
constexpr uint32_t kMinBlinkPeriodMs = 2;

// Calcula si la fase de parpadeo esta en la mitad "encendido".
// La resta en uint32_t es correcta aunque millis() desborde.
bool blinkOutput(uint32_t nowMs, uint32_t startMs, uint32_t periodMs) {
  const uint32_t elapsed = nowMs - startMs;
  const uint32_t phase = elapsed % periodMs;
  return phase < (periodMs / 2);
}

}  // namespace

const char* commandName(Command command) {
  switch (command) {
    case Command::kOff:   return "OFF";
    case Command::kOn:    return "ON";
    case Command::kBlink: return "BLINK";
  }
  return "?";
}

const char* sourceName(Source source) {
  switch (source) {
    case Source::kNone:   return "NONE";
    case Source::kDcc:    return "DCC";
    case Source::kEspNow: return "ESPNOW";
    case Source::kWeb:    return "WEB";
    case Source::kBench:  return "BENCH";
  }
  return "?";
}

void LightingManager::begin(const ilum::ConfigData& cfg, uint32_t nowMs) {
  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
    channels_[i] = ChannelState{};
  }
  outputMask_ = 0;
  applyConfig(cfg);
  (void)nowMs;  // reservado para futuras inicializaciones dependientes del tiempo
  tick(nowMs);
}

void LightingManager::applyConfig(const ilum::ConfigData& cfg) {
  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
    const ilum::ChannelConfig& chCfg = cfg.channels[i];
    channels_[i].behavior = (chCfg.behavior == ilum::kBehaviorBlink)
                                ? ilum::kBehaviorBlink
                                : ilum::kBehaviorSteady;
    channels_[i].blinkPeriodMs = chCfg.blinkPeriodMs;
  }
}

void LightingManager::setCommand(uint8_t channel, Command command,
                                 Source source, uint32_t nowMs) {
  if (channel >= ilum::kChannelCount) return;

  ChannelState& state = channels_[channel];
  if (command != state.command) {
    state.command = command;
    // Cada cambio de comando reinicia la fase de parpadeo (empieza encendido).
    state.blinkStartMs = nowMs;
  }
  state.source = source;
}

bool LightingManager::evaluateOutput(const ChannelState& state,
                                     uint32_t nowMs) {
  switch (state.command) {
    case Command::kOff:
      return false;

    case Command::kOn:
      if (state.behavior == ilum::kBehaviorBlink) {
        uint32_t period = state.blinkPeriodMs;
        if (period < kMinBlinkPeriodMs) period = kMinBlinkPeriodMs;
        return blinkOutput(nowMs, state.blinkStartMs, period);
      }
      return true;

    case Command::kBlink: {
      uint32_t period = state.blinkPeriodMs;
      if (period < kMinBlinkPeriodMs) period = kMinBlinkPeriodMs;
      return blinkOutput(nowMs, state.blinkStartMs, period);
    }
  }
  return false;
}

uint8_t LightingManager::tick(uint32_t nowMs) {
  uint8_t mask = 0;
  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
    ChannelState& state = channels_[i];
    state.output = evaluateOutput(state, nowMs);
    if (state.output) {
      mask |= static_cast<uint8_t>(1u << i);
    }
  }
  outputMask_ = mask;
  return mask;
}

Command LightingManager::command(uint8_t channel) const {
  if (channel >= ilum::kChannelCount) return Command::kOff;
  return channels_[channel].command;
}

Source LightingManager::source(uint8_t channel) const {
  if (channel >= ilum::kChannelCount) return Source::kNone;
  return channels_[channel].source;
}

bool LightingManager::outputOn(uint8_t channel) const {
  if (channel >= ilum::kChannelCount) return false;
  return channels_[channel].output;
}

}  // namespace lighting
