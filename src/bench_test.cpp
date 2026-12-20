// ============================================================================
// bench_test.cpp - Secuencia de banco para verificar el mapeo GPIO -> CN_LED
//                  y el parpadeo simultaneo no bloqueante.
// ============================================================================

#if defined(LIGHTING_BENCH_TEST)

#include "bench_test.h"

#include "diagnostics.h"

namespace bench_test {

namespace {

constexpr uint8_t kStepCount = 12;

struct StepDef {
  const char* name;
  uint32_t durationMs;
};

// Pasos:
//   0      : todos OFF (referencia)
//   1      : todos ON
//   2..9   : solo un canal ON (canal 1..8) -> verifica mapeo CN_LEDx
//   10     : todos OFF
//   11     : todos BLINK (parpadeo simultaneo, periodo 1000 ms por defecto)
constexpr StepDef kSteps[kStepCount] = {
    {"BENCH todos OFF", 500},
    {"BENCH todos ON", 2000},
    {"BENCH solo canal 1 (CN_LED1)", 1000},
    {"BENCH solo canal 2 (CN_LED2)", 1000},
    {"BENCH solo canal 3 (CN_LED3)", 1000},
    {"BENCH solo canal 4 (CN_LED4)", 1000},
    {"BENCH solo canal 5 (CN_LED5)", 1000},
    {"BENCH solo canal 6 (CN_LED6)", 1000},
    {"BENCH solo canal 7 (CN_LED7)", 1000},
    {"BENCH solo canal 8 (CN_LED8)", 1000},
    {"BENCH todos OFF", 1000},
    {"BENCH todos BLINK (1000 ms)", 4000},
};

uint8_t g_step = 0;
uint32_t g_stepStartMs = 0;

void applyStep(lighting::LightingManager& lighting, uint8_t step,
               uint32_t nowMs) {
  if (step == 1) {
    for (uint8_t ch = 0; ch < ilum::kChannelCount; ++ch) {
      lighting.setCommand(ch, lighting::Command::kOn, lighting::Source::kBench,
                          nowMs, 0);
    }
  } else if (step >= 2 && step <= 9) {
    const uint8_t active = static_cast<uint8_t>(step - 2);
    for (uint8_t ch = 0; ch < ilum::kChannelCount; ++ch) {
      lighting.setCommand(ch,
                          (ch == active) ? lighting::Command::kOn
                                         : lighting::Command::kOff,
                          lighting::Source::kBench, nowMs, 0);
    }
  } else if (step == 11) {
    for (uint8_t ch = 0; ch < ilum::kChannelCount; ++ch) {
      lighting.setCommand(ch, lighting::Command::kBlink,
                          lighting::Source::kBench, nowMs, 0);
    }
  } else {
    for (uint8_t ch = 0; ch < ilum::kChannelCount; ++ch) {
      lighting.setCommand(ch, lighting::Command::kOff,
                          lighting::Source::kBench, nowMs, 0);
    }
  }
  diagnostics::logf(diagnostics::Level::kInfo, "[%s]", kSteps[step].name);
}

}  // namespace

void begin(lighting::LightingManager& lighting, uint32_t nowMs) {
  g_step = 0;
  g_stepStartMs = nowMs;
  applyStep(lighting, g_step, nowMs);
}

void tick(lighting::LightingManager& lighting, uint32_t nowMs) {
  if ((nowMs - g_stepStartMs) < kSteps[g_step].durationMs) return;

  g_step = static_cast<uint8_t>((g_step + 1) % kStepCount);
  g_stepStartMs = nowMs;
  applyStep(lighting, g_step, nowMs);
}

}  // namespace bench_test

#endif  // LIGHTING_BENCH_TEST
