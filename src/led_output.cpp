// ============================================================================
// led_output.cpp - Implementacion de la etapa de salida directa/WS2812B.
// ============================================================================

#include "led_output.h"

#include <Adafruit_NeoPixel.h>
#include <Arduino.h>

#include "diagnostics.h"
#include "hardware.h"

namespace led_output {

namespace {

// Objeto global estatico (Adafruit_NeoPixel recomienda construirlo antes de
// lanzar tareas; en ESP32 usa RMT para generar la senal WS2812B).
Adafruit_NeoPixel g_strip(ilum::kChannelCount, hardware::kWs2812Pin,
                          NEO_GRB + NEO_KHZ800);

bool g_initialized = false;
uint8_t g_mode = ilum::kLedModeDirect;
uint8_t g_lastMask = 0;
bool g_forceRefresh = true;
bool g_stripBegan = false;

void ensureStripBegun() {
  if (g_stripBegan) return;
  g_strip.begin();
  g_strip.clear();
  g_strip.show();
  g_stripBegan = true;
}

void setStripMask(uint8_t mask) {
  ensureStripBegun();
  const uint32_t onColor = g_strip.Color(0xFF, 0xFF, 0xFF);  // blanco fijo
  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
    const bool on = (mask & static_cast<uint8_t>(1u << i)) != 0;
    g_strip.setPixelColor(i, on ? onColor : 0);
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
  g_mode = mode;
  g_initialized = true;

  if (mode == ilum::kLedModeDirect) {
    // Si se venia de WS2812B, apagar la tira.
    turnStripOff();
    g_forceRefresh = true;
  } else {
    // En modo tira las salidas MOSFET directas quedan apagadas.
    hardware::setAllChannels(false);
    ensureStripBegun();
    g_forceRefresh = true;
  }

  if (first || modeChanged) {
    if (mode == ilum::kLedModeWs2812) {
      diagnostics::log(diagnostics::Level::kInfo,
                       "[LED] Salida WS2812B activa (GPIO1, 8 LEDs)");
    } else {
      diagnostics::log(diagnostics::Level::kInfo,
                       "[LED] Salida directa activa (8 GPIO)");
    }
  }
}

}  // namespace

void begin(const ilum::ConfigData& cfg) {
  g_initialized = false;
  g_mode = ilum::kLedModeDirect;
  g_lastMask = 0;
  g_forceRefresh = true;
  applyMode(cfg.ledMode);
}

void applyConfig(const ilum::ConfigData& cfg) { applyMode(cfg.ledMode); }

void applyMask(uint8_t mask) {
  if (!g_initialized) return;
  if (!g_forceRefresh && mask == g_lastMask) return;

  if (g_mode == ilum::kLedModeWs2812) {
    setStripMask(mask);
  } else {
    const uint8_t changed = g_forceRefresh
                                ? 0xFF
                                : static_cast<uint8_t>(mask ^ g_lastMask);
    for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
      if ((changed & static_cast<uint8_t>(1u << i)) != 0) {
        hardware::setChannel(i, (mask & static_cast<uint8_t>(1u << i)) != 0);
      }
    }
  }
  g_lastMask = mask;
  g_forceRefresh = false;
}

}  // namespace led_output
