// ============================================================================
// led_output.cpp - Implementacion de la etapa de salida directa/WS2812B.
// ============================================================================

#include "led_output.h"

#include <Adafruit_NeoPixel.h>
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <soc/gpio_struct.h>

#include <cstring>

#include "diagnostics.h"
#include "hardware.h"

namespace led_output {

namespace {

// --- Tira WS2812B -----------------------------------------------------------

// Objeto global estatico (Adafruit_NeoPixel recomienda construirlo antes de
// lanzar tareas; en ESP32 usa RMT para generar la senal WS2812B).
Adafruit_NeoPixel g_strip(ilum::kChannelCount, hardware::kWs2812Pin,
                          NEO_GRB + NEO_KHZ800);

// --- PWM por software para las 8 salidas directas ---------------------------

constexpr uint32_t kPwmTickHz = 20000;  // 100 pasos -> 200 Hz de PWM
constexpr uint8_t kPwmSteps = 100;

hw_timer_t* g_pwmTimer = nullptr;
bool g_pwmRunning = false;
uint32_t g_pinBits[ilum::kChannelCount] = {0};
volatile uint8_t g_pwmLevels[ilum::kChannelCount] = {0};
volatile uint8_t g_pwmTick = 0;
uint32_t g_isrOnMask = 0;
portMUX_TYPE g_pwmMux = portMUX_INITIALIZER_UNLOCKED;

// ISR del timer (20 kHz): genera la senal PWM por registro directo de GPIO.
void IRAM_ATTR pwmIsr() {
  const uint8_t tick = g_pwmTick;
  uint32_t onMask = 0;
  portENTER_CRITICAL_ISR(&g_pwmMux);
  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
    if (g_pwmLevels[i] > tick) onMask |= g_pinBits[i];
  }
  portEXIT_CRITICAL_ISR(&g_pwmMux);

  const uint32_t toOn = onMask & ~g_isrOnMask;
  const uint32_t toOff = g_isrOnMask & ~onMask;
  if (toOff != 0) GPIO.out_w1tc.val = toOff;
  if (toOn != 0) GPIO.out_w1ts.val = toOn;
  g_isrOnMask = onMask;
  g_pwmTick = (tick >= kPwmSteps - 1) ? 0 : static_cast<uint8_t>(tick + 1);
}

bool ensurePwmTimer() {
  if (g_pwmTimer != nullptr) return true;
  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
    g_pinBits[i] = 1u << hardware::kChannelPins[i];
  }
  g_pwmTimer = timerBegin(kPwmTickHz);
  if (g_pwmTimer == nullptr) {
    diagnostics::log(diagnostics::Level::kError,
                     "[LED] No se pudo crear el timer PWM");
    return false;
  }
  timerAttachInterrupt(g_pwmTimer, &pwmIsr);
  timerAlarm(g_pwmTimer, 1, true, 0);
  return true;
}

void startPwm() {
  if (g_pwmRunning) return;
  if (!ensurePwmTimer()) return;
  g_pwmTick = 0;
  g_isrOnMask = 0;
  timerStart(g_pwmTimer);
  g_pwmRunning = true;
}

void stopPwm() {
  if (!g_pwmRunning) return;
  timerStop(g_pwmTimer);
  g_pwmRunning = false;
  g_pwmTick = 0;
  g_isrOnMask = 0;
}

// --- Estado comun -----------------------------------------------------------

bool g_initialized = false;
uint8_t g_mode = ilum::kLedModeDirect;
uint8_t g_lastLevels[ilum::kChannelCount] = {0};
bool g_forceRefresh = true;
bool g_stripBegan = false;

void ensureStripBegun() {
  if (g_stripBegan) return;
  g_strip.begin();
  g_strip.clear();
  g_strip.show();
  g_stripBegan = true;
}

void setStripLevels(const uint8_t levels[ilum::kChannelCount]) {
  ensureStripBegun();
  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
    // Blanco fijo escalado por el brillo (0..100 % -> 0..255).
    const uint8_t value =
        static_cast<uint8_t>((static_cast<uint16_t>(levels[i]) * 255u + 50u) /
                             100u);
    g_strip.setPixelColor(i, g_strip.Color(value, value, value));
  }
  g_strip.show();
}

void turnStripOff() {
  if (!g_stripBegan) return;
  g_strip.clear();
  g_strip.show();
}

void applyMode(uint8_t mode) {
  if (mode != ilum::kLedModeDirect && mode != ilum::kLedModeWs2812) {
    mode = ilum::kLedModeDirect;
  }
  const bool first = !g_initialized;
  const bool modeChanged = (mode != g_mode);
  if (!first && !modeChanged) return;

  // Apagar la salida anterior antes de conmutar.
  stopPwm();
  turnStripOff();
  hardware::setAllChannels(false);

  g_mode = mode;
  g_initialized = true;

  if (mode == ilum::kLedModeWs2812) {
    ensureStripBegun();
  } else {
    portENTER_CRITICAL(&g_pwmMux);
    for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
      g_pwmLevels[i] = 0;
    }
    portEXIT_CRITICAL(&g_pwmMux);
    startPwm();
  }
  g_forceRefresh = true;

  if (mode == ilum::kLedModeWs2812) {
    diagnostics::log(diagnostics::Level::kInfo,
                     "[LED] Salida WS2812B activa (GPIO2, 8 LEDs)");
  } else {
    diagnostics::log(diagnostics::Level::kInfo,
                     "[LED] Salida directa PWM activa (8 GPIO)");
  }
}

}  // namespace

void begin(const ilum::ConfigData& cfg) {
  g_initialized = false;
  g_mode = ilum::kLedModeDirect;
  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) g_lastLevels[i] = 0;
  g_forceRefresh = true;
  applyMode(cfg.ledMode);
}

void applyConfig(const ilum::ConfigData& cfg) { applyMode(cfg.ledMode); }

void applyLevels(const uint8_t levels[ilum::kChannelCount]) {
  if (!g_initialized) return;

  uint8_t clamped[ilum::kChannelCount];
  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
    clamped[i] = (levels[i] > 100) ? 100 : levels[i];
  }
  if (!g_forceRefresh &&
      std::memcmp(clamped, g_lastLevels, ilum::kChannelCount) == 0) {
    return;
  }

  if (g_mode == ilum::kLedModeWs2812) {
    setStripLevels(clamped);
  } else if (g_pwmRunning) {
    portENTER_CRITICAL(&g_pwmMux);
    for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
      g_pwmLevels[i] = clamped[i];
    }
    portEXIT_CRITICAL(&g_pwmMux);
  } else {
    // Respaldo si el timer PWM no pudo iniciarse: salida digital ON/OFF.
    for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
      hardware::setChannel(i, clamped[i] > 0);
    }
  }

  std::memcpy(g_lastLevels, clamped, ilum::kChannelCount);
  g_forceRefresh = false;
}

}  // namespace led_output
