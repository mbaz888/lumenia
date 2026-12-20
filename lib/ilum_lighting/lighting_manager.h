// ============================================================================
// lighting_manager.h - Control de los 8 canales de iluminacion (logica pura)
//
// Sin dependencias de Arduino: la salida se expone como brillo 0..100 % por
// canal y la aplicacion fisica (PWM directo o WS2812B) la realiza led_output.
// Las fuentes de comandos (DCC, ESP-NOW, web, secuencia) solo llaman a
// setCommand(), setBrightness() o a la API de secuencias; el modulo no conoce
// ninguna comunicacion.
//
// Comandos absolutos por canal (ultimo comando recibido gana):
//   kOff   -> apagado (fader hasta 0)
//   kOn    -> encendido al nivel de brillo del canal, segun comportamiento
//             configurado (fijo o parpadeo)
//   kBlink -> parpadeo forzado (usa blinkPeriodMs del canal)
// setBrightness(0..100) fija el nivel de brillo del canal; 0 apaga.
// El fader interpola linealmente entre el nivel visible y el objetivo usando
// el fadeMs configurado del canal o el override indicado (0 = instantaneo).
//
// Secuencias: hasta 10 pasos de 30 s, ciclicas. Cada paso define por canal
// una accion OFF / ON / FLASH_TV / FLASH_TUBE. Mientras hay una secuencia en
// curso, un comando manual sobre un canal cancela la secuencia (los canales
// que estaban en FLASH se apagan con fader y el resto conserva su estado).
// ============================================================================

#pragma once

#include <cstdint>

#include <ilum_config.h>

namespace lighting {

enum class Command : uint8_t {
  kOff = 0,
  kOn = 1,
  kBlink = 2,
};

enum class Source : uint8_t {
  kNone = 0,
  kDcc = 1,
  kEspNow = 2,
  kWeb = 3,
  kBench = 4,
  kSequence = 5,
};

// Valor centinela: usar el fadeMs configurado del canal.
constexpr uint16_t kUseChannelFadeMs = 0xFFFF;

const char* commandName(Command command);
const char* sourceName(Source source);

class LightingManager {
 public:
  // Inicializa: todos los canales apagados, sin comando.
  void begin(const ilum::ConfigData& cfg, uint32_t nowMs);

  // Actualiza comportamiento, periodos, fader y secuencia desde la
  // configuracion sin alterar los comandos de canal. Si habia una secuencia en
  // curso la detiene.
  void applyConfig(const ilum::ConfigData& cfg, uint32_t nowMs);

  // Aplica un comando ON/OFF/BLINK absoluto a un canal (0..7).
  void setCommand(uint8_t channel, Command command, Source source,
                  uint32_t nowMs, uint16_t fadeOverrideMs = kUseChannelFadeMs);

  // Fija el brillo del canal (0..100 %). Con brillo > 0 enciende el canal si
  // estaba apagado; con 0 lo apaga conservando el ultimo nivel.
  void setBrightness(uint8_t channel, uint8_t brightnessPercent, Source source,
                     uint32_t nowMs, uint16_t fadeOverrideMs = kUseChannelFadeMs);

  // --- Secuencias ----------------------------------------------------------
  // Arranca la secuencia en el paso 0. Devuelve false si no hay pasos.
  bool startSequence(uint32_t nowMs);
  // Salta al paso indicado (y arranca la secuencia si estaba parada).
  bool jumpSequenceStep(uint8_t step, uint32_t nowMs);
  // Detiene la secuencia y apaga todos los canales (con fader de canal).
  void stopSequence(uint32_t nowMs);

  bool sequenceRunning() const { return sequenceRunning_; }
  uint8_t sequenceStep() const { return sequenceStep_; }
  uint8_t sequenceStepCount() const { return sequenceStepCount_; }

  // Actualiza el estado temporal/fader/secuencia y devuelve mascara de
  // canales con brillo > 0 (bit 0 = canal 1).
  uint8_t tick(uint32_t nowMs);

  Command command(uint8_t channel) const;
  Source source(uint8_t channel) const;
  bool outputOn(uint8_t channel) const;
  // Brillo real de salida del canal en el ultimo tick (0..100 %).
  uint8_t outputBrightness(uint8_t channel) const;
  uint8_t outputMask() const { return outputMask_; }

 private:
  struct ChannelState {
    Command command = Command::kOff;
    Source source = Source::kNone;
    bool output = false;
    uint32_t blinkStartMs = 0;
    uint8_t behavior = ilum::kBehaviorSteady;
    uint16_t blinkPeriodMs = ilum::kDefaultBlinkPeriodMs;
    uint16_t fadeMs = ilum::kDefaultFadeMs;
    uint16_t brightnessLevel = 1000;  // nivel ON (0..1000 = 0..100 %)
    uint16_t fadeFrom = 0;
    uint16_t fadeTo = 0;
    uint32_t fadeStartMs = 0;
    uint32_t fadeDurationMs = 0;
    uint16_t level = 0;               // nivel de salida actual (0..1000)
    bool steadyOverride = false;      // la secuencia fuerza encendido fijo
    uint8_t flashMode = 0;            // 0 o kSeqActionFlashTv/FlashTube
    uint16_t flashValue = 0;          // 0..1000
    uint32_t flashNextMs = 0;
    uint32_t flashRng = 0;
  };

  static bool isBlinkingState(const ChannelState& state);
  static bool blinkPhaseOn(uint32_t nowMs, uint32_t startMs, uint32_t periodMs);
  static uint16_t computeFadeLevel(const ChannelState& state, uint32_t nowMs);
  static uint16_t visibleLevel(const ChannelState& state, uint32_t nowMs);
  static uint16_t evaluateNormal(const ChannelState& state, uint32_t nowMs);
  static void startFade(ChannelState& state, uint16_t from, uint16_t to,
                        uint16_t fadeMs, uint32_t nowMs);
  static void updateFlash(ChannelState& state, uint32_t nowMs);

  void applyChannelCommand(uint8_t channel, Command command, Source source,
                           uint32_t nowMs, uint16_t fadeOverrideMs,
                           bool forceSteady, bool interruptSequence);
  void applyStep(uint8_t step, uint32_t nowMs);
  void cancelSequenceForCommand(uint32_t nowMs);

  ChannelState channels_[ilum::kChannelCount];
  ilum::SequenceStepConfig sequenceSteps_[ilum::kMaxSequenceSteps];
  uint8_t sequenceStepCount_ = 0;
  bool sequenceRunning_ = false;
  uint8_t sequenceStep_ = 0;
  uint32_t sequenceStepStartMs_ = 0;
  uint8_t outputMask_ = 0;
};

}  // namespace lighting
