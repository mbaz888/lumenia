// ============================================================================
// lighting_manager.cpp - Implementacion del control de iluminacion.
// ============================================================================

#include "lighting_manager.h"

#include <cstring>

namespace lighting {

namespace {

// Periodo minimo defensivo (la configuracion valida >= 100 ms).
constexpr uint32_t kMinBlinkPeriodMs = 2;

// Generador pseudoaleatorio xorshift32 (para los patrones FLASH).
uint32_t nextRandom(uint32_t& state) {
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}

uint32_t clampBlinkPeriod(uint32_t periodMs) {
  return (periodMs < kMinBlinkPeriodMs) ? kMinBlinkPeriodMs : periodMs;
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
    case Source::kNone:     return "NONE";
    case Source::kDcc:      return "DCC";
    case Source::kEspNow:   return "ESPNOW";
    case Source::kWeb:      return "WEB";
    case Source::kBench:    return "BENCH";
    case Source::kSequence: return "SEQ";
  }
  return "?";
}

bool LightingManager::blinkPhaseOn(uint32_t nowMs, uint32_t startMs,
                                   uint32_t periodMs) {
  const uint32_t elapsed = nowMs - startMs;
  const uint32_t phase = elapsed % periodMs;
  return phase < (periodMs / 2);
}

bool LightingManager::isBlinkingState(const ChannelState& state) {
  if (state.flashMode != 0) return false;
  if (state.command == Command::kBlink) return true;
  return (state.command == Command::kOn) &&
         (state.behavior == ilum::kBehaviorBlink) && !state.steadyOverride;
}

uint16_t LightingManager::computeFadeLevel(const ChannelState& state,
                                           uint32_t nowMs) {
  if (state.fadeDurationMs == 0) return state.fadeTo;
  const uint32_t elapsed = nowMs - state.fadeStartMs;
  if (elapsed >= state.fadeDurationMs) return state.fadeTo;
  const int32_t delta =
      static_cast<int32_t>(state.fadeTo) - static_cast<int32_t>(state.fadeFrom);
  int32_t value = static_cast<int32_t>(state.fadeFrom) +
                  (delta * static_cast<int32_t>(elapsed)) /
                      static_cast<int32_t>(state.fadeDurationMs);
  if (value < 0) value = 0;
  if (value > 1000) value = 1000;
  return static_cast<uint16_t>(value);
}

uint16_t LightingManager::visibleLevel(const ChannelState& state,
                                       uint32_t nowMs) {
  if (state.flashMode != 0) return state.flashValue;
  if (isBlinkingState(state)) {
    const uint32_t period = clampBlinkPeriod(state.blinkPeriodMs);
    return blinkPhaseOn(nowMs, state.blinkStartMs, period)
               ? state.brightnessLevel
               : 0;
  }
  return computeFadeLevel(state, nowMs);
}

uint16_t LightingManager::evaluateNormal(const ChannelState& state,
                                         uint32_t nowMs) {
  if (isBlinkingState(state)) {
    const uint32_t period = clampBlinkPeriod(state.blinkPeriodMs);
    return blinkPhaseOn(nowMs, state.blinkStartMs, period)
               ? state.brightnessLevel
               : 0;
  }
  return computeFadeLevel(state, nowMs);
}

void LightingManager::startFade(ChannelState& state, uint16_t from,
                                uint16_t to, uint16_t fadeMs,
                                uint32_t nowMs) {
  state.fadeFrom = from;
  state.fadeTo = to;
  state.fadeStartMs = nowMs;
  if (fadeMs == 0 || from == to) {
    state.fadeDurationMs = 0;
    state.fadeFrom = to;
  } else {
    state.fadeDurationMs = fadeMs;
  }
}

void LightingManager::updateFlash(ChannelState& state, uint32_t nowMs) {
  if (state.flashMode == ilum::kSeqActionFlashTv) {
    // Luz de television: cambios rapidos y aleatorios de brillo (30..100 %).
    if (nowMs < state.flashNextMs) return;
    const uint32_t r1 = nextRandom(state.flashRng);
    const uint32_t r2 = nextRandom(state.flashRng);
    if (state.flashRng == 0) state.flashRng = 1;
    state.flashValue = static_cast<uint16_t>(300 + (r1 % 701));
    state.flashNextMs = nowMs + 60 + (r2 % 220);
    return;
  }
  if (state.flashMode == ilum::kSeqActionFlashTube) {
    // Fluorescente averiada: rafagas de encendido/apagado irregulares.
    uint8_t guard = 0;
    while (nowMs >= state.flashNextMs && guard < 8) {
      ++guard;
      uint32_t r = nextRandom(state.flashRng);
      if (state.flashRng == 0) state.flashRng = 1;
      const uint32_t kind = r % 100;
      const uint32_t span = (r >> 8);
      if (state.flashValue > 0) {
        state.flashValue = 0;
        state.flashNextMs =
            nowMs + ((kind < 15) ? (300 + (span % 1200)) : (30 + (span % 120)));
      } else {
        state.flashValue = 1000;
        state.flashNextMs =
            nowMs + ((kind < 20) ? (500 + (span % 1500)) : (30 + (span % 120)));
      }
    }
  }
}

void LightingManager::begin(const ilum::ConfigData& cfg, uint32_t nowMs) {
  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
    channels_[i] = ChannelState{};
  }
  sequenceStepCount_ = 0;
  sequenceRunning_ = false;
  sequenceStep_ = 0;
  sequenceStepStartMs_ = 0;
  outputMask_ = 0;

  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
    channels_[i].behavior = (cfg.channels[i].behavior == ilum::kBehaviorBlink)
                                ? ilum::kBehaviorBlink
                                : ilum::kBehaviorSteady;
    channels_[i].blinkPeriodMs = cfg.channels[i].blinkPeriodMs;
    channels_[i].fadeMs = cfg.channels[i].fadeMs;
  }
  sequenceStepCount_ = (cfg.sequenceStepCount <= ilum::kMaxSequenceSteps)
                           ? cfg.sequenceStepCount
                           : ilum::kMaxSequenceSteps;
  std::memcpy(sequenceSteps_, cfg.sequenceSteps, sizeof(sequenceSteps_));
  tick(nowMs);
}

void LightingManager::applyConfig(const ilum::ConfigData& cfg, uint32_t nowMs) {
  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
    channels_[i].behavior = (cfg.channels[i].behavior == ilum::kBehaviorBlink)
                                ? ilum::kBehaviorBlink
                                : ilum::kBehaviorSteady;
    channels_[i].blinkPeriodMs = cfg.channels[i].blinkPeriodMs;
    channels_[i].fadeMs = cfg.channels[i].fadeMs;
  }
  sequenceStepCount_ = (cfg.sequenceStepCount <= ilum::kMaxSequenceSteps)
                           ? cfg.sequenceStepCount
                           : ilum::kMaxSequenceSteps;
  std::memcpy(sequenceSteps_, cfg.sequenceSteps, sizeof(sequenceSteps_));
  if (sequenceRunning_) {
    stopSequence(nowMs);
  }
}

void LightingManager::cancelSequenceForCommand(uint32_t nowMs) {
  if (!sequenceRunning_) return;
  sequenceRunning_ = false;
  for (uint8_t ch = 0; ch < ilum::kChannelCount; ++ch) {
    ChannelState& state = channels_[ch];
    if (state.flashMode != 0) {
      const uint16_t current = visibleLevel(state, nowMs);
      state.flashMode = 0;
      state.command = Command::kOff;
      state.steadyOverride = false;
      startFade(state, current, 0, state.fadeMs, nowMs);
    }
  }
}

void LightingManager::applyChannelCommand(uint8_t channel, Command command,
                                          Source source, uint32_t nowMs,
                                          uint16_t fadeOverrideMs,
                                          bool forceSteady,
                                          bool interruptSequence) {
  if (channel >= ilum::kChannelCount) return;

  ChannelState& state = channels_[channel];
  const bool wasSequenceRunning = sequenceRunning_;
  const uint16_t currentVisible = visibleLevel(state, nowMs);

  if (interruptSequence && wasSequenceRunning) {
    cancelSequenceForCommand(nowMs);
  }

  const bool wasFlash = (state.flashMode != 0);
  state.flashMode = 0;

  const uint16_t fadeMs =
      (fadeOverrideMs == kUseChannelFadeMs) ? state.fadeMs : fadeOverrideMs;

  const bool sameCommand = !wasSequenceRunning && !wasFlash &&
                           state.command == command &&
                           state.steadyOverride == forceSteady;
  if (sameCommand) {
    state.source = source;
    return;
  }

  state.command = command;
  state.source = source;
  state.steadyOverride = forceSteady;

  if (command == Command::kOff) {
    startFade(state, currentVisible, 0, fadeMs, nowMs);
    return;
  }

  const bool blinkRequested =
      (command == Command::kBlink) ||
      ((command == Command::kOn) && !forceSteady &&
       (state.behavior == ilum::kBehaviorBlink));

  if (blinkRequested) {
    state.blinkStartMs = nowMs;
    state.fadeFrom = state.brightnessLevel;
    state.fadeTo = state.brightnessLevel;
    state.fadeStartMs = nowMs;
    state.fadeDurationMs = 0;
  } else {
    startFade(state, currentVisible, state.brightnessLevel, fadeMs, nowMs);
  }
}

void LightingManager::setCommand(uint8_t channel, Command command,
                                 Source source, uint32_t nowMs,
                                 uint16_t fadeOverrideMs) {
  applyChannelCommand(channel, command, source, nowMs, fadeOverrideMs, false,
                      true);
}

void LightingManager::setBrightness(uint8_t channel, uint8_t brightnessPercent,
                                    Source source, uint32_t nowMs,
                                    uint16_t fadeOverrideMs) {
  if (channel >= ilum::kChannelCount) return;
  if (brightnessPercent > 100) brightnessPercent = 100;

  if (brightnessPercent == 0) {
    // Brillos 0 %: apagar conservando el ultimo nivel ON.
    applyChannelCommand(channel, Command::kOff, source, nowMs, fadeOverrideMs,
                        false, true);
    return;
  }

  ChannelState& state = channels_[channel];
  const bool wasSequenceRunning = sequenceRunning_;
  const uint16_t currentVisible = visibleLevel(state, nowMs);

  if (wasSequenceRunning) {
    cancelSequenceForCommand(nowMs);
  }
  state.flashMode = 0;
  // Un ajuste de brillo manual sobre un canal tomado por la secuencia lo
  // devuelve al comportamiento normal configurado.
  if (state.steadyOverride) {
    state.steadyOverride = false;
    state.blinkStartMs = nowMs;
  }

  const uint16_t newLevel = static_cast<uint16_t>(brightnessPercent) * 10;
  const uint16_t fadeMs =
      (fadeOverrideMs == kUseChannelFadeMs) ? state.fadeMs : fadeOverrideMs;
  const uint16_t previousLevel = state.brightnessLevel;
  state.brightnessLevel = newLevel;
  state.source = source;

  if (state.command == Command::kOff) {
    state.steadyOverride = false;
    state.command = Command::kOn;
    if (state.behavior == ilum::kBehaviorBlink) {
      state.blinkStartMs = nowMs;
      state.fadeFrom = state.fadeTo = newLevel;
      state.fadeStartMs = nowMs;
      state.fadeDurationMs = 0;
    } else {
      startFade(state, currentVisible, newLevel, fadeMs, nowMs);
    }
    return;
  }

  if (isBlinkingState(state)) {
    state.fadeFrom = state.fadeTo = newLevel;
    state.fadeDurationMs = 0;
    return;
  }

  if (newLevel != previousLevel || wasSequenceRunning) {
    startFade(state, currentVisible, newLevel, fadeMs, nowMs);
  }
}

void LightingManager::applyStep(uint8_t step, uint32_t nowMs) {
  if (step >= sequenceStepCount_) return;
  const ilum::SequenceStepConfig& configStep = sequenceSteps_[step];

  for (uint8_t ch = 0; ch < ilum::kChannelCount; ++ch) {
    ChannelState& state = channels_[ch];
    const uint8_t action = configStep.actions[ch];

    if (action == ilum::kSeqActionFlashTv ||
        action == ilum::kSeqActionFlashTube) {
      state.command = Command::kOn;
      state.source = Source::kSequence;
      state.steadyOverride = true;
      state.flashMode = action;
      state.flashValue = 0;
      state.flashNextMs = nowMs;
      state.fadeFrom = state.brightnessLevel;
      state.fadeTo = state.brightnessLevel;
      state.fadeStartMs = nowMs;
      state.fadeDurationMs = 0;
      uint32_t seed =
          0x9E3779B9u ^ (static_cast<uint32_t>(ch + 1) * 0x85EBCA6Bu) ^
          (nowMs * 2654435761u) ^ (static_cast<uint32_t>(step + 1) << 16);
      state.flashRng = (seed == 0) ? 1u : seed;
    } else if (action == ilum::kSeqActionOn) {
      applyChannelCommand(ch, Command::kOn, Source::kSequence, nowMs,
                          kUseChannelFadeMs, true, false);
    } else {
      applyChannelCommand(ch, Command::kOff, Source::kSequence, nowMs,
                          kUseChannelFadeMs, false, false);
    }
  }
}

bool LightingManager::startSequence(uint32_t nowMs) {
  if (sequenceStepCount_ == 0) return false;
  sequenceRunning_ = true;
  sequenceStep_ = 0;
  sequenceStepStartMs_ = nowMs;
  applyStep(0, nowMs);
  return true;
}

bool LightingManager::jumpSequenceStep(uint8_t step, uint32_t nowMs) {
  if (step >= sequenceStepCount_) return false;
  sequenceRunning_ = true;
  sequenceStep_ = step;
  sequenceStepStartMs_ = nowMs;
  applyStep(step, nowMs);
  return true;
}

void LightingManager::stopSequence(uint32_t nowMs) {
  if (!sequenceRunning_) return;
  sequenceRunning_ = false;
  for (uint8_t ch = 0; ch < ilum::kChannelCount; ++ch) {
    applyChannelCommand(ch, Command::kOff, Source::kSequence, nowMs,
                        kUseChannelFadeMs, false, false);
  }
}

uint8_t LightingManager::tick(uint32_t nowMs) {
  if (sequenceRunning_ && sequenceStepCount_ > 0) {
    const uint32_t elapsed = nowMs - sequenceStepStartMs_;
    if (elapsed >= ilum::kSequenceStepDurationMs) {
      const uint32_t advance = elapsed / ilum::kSequenceStepDurationMs;
      sequenceStep_ = static_cast<uint8_t>(
          (sequenceStep_ + advance) % sequenceStepCount_);
      sequenceStepStartMs_ = nowMs;
      applyStep(sequenceStep_, nowMs);
    }
  }

  uint8_t mask = 0;
  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
    ChannelState& state = channels_[i];
    uint16_t level;
    if (state.flashMode != 0) {
      updateFlash(state, nowMs);
      level = state.flashValue;
    } else {
      level = evaluateNormal(state, nowMs);
    }
    state.level = level;
    state.output = (level > 0);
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

uint8_t LightingManager::outputBrightness(uint8_t channel) const {
  if (channel >= ilum::kChannelCount) return 0;
  return static_cast<uint8_t>((channels_[channel].level + 5) / 10);
}

}  // namespace lighting
