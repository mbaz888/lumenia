// ============================================================================
// hardware.cpp - Implementacion de la capa de GPIO.
// ============================================================================

#include "hardware.h"

#include <Arduino.h>

namespace hardware {

void begin() {
  // Nota: en arduino-esp32 3.x digitalWrite() exige que el pin ya sea GPIO
  // (pinMode primero). pinMode(OUTPUT) deja el registro de salida a 0.

  // Indicador rojo en GPIO8 apagado (activo a nivel bajo -> HIGH). GPIO8 es
  // strapping: un pull-up externo 10k a 3V3 garantiza nivel alto en reset.
  pinMode(kStatusLedPin, OUTPUT);
  setStatusLed(false);

  // Canales apagados (activo a nivel alto -> LOW): sin transitorio visible.
  // Todos los pines de canal son no-strapping.
  for (uint8_t i = 0; i < kChannelCount; ++i) {
    pinMode(kChannelPins[i], OUTPUT);
  }
  setAllChannels(false);

  // Pulsador a GND con pull-up interno.
  pinMode(kSwitchPin, INPUT_PULLUP);

  // Entrada DCC desde el optoacoplador TLP2361 (alimentado a 3V3).
  pinMode(kDccInputPin, INPUT);

  // GPIO2 (WS2812B) no se configura aqui: en modo directo queda como entrada
  // de alta impedancia y el pull-up externo 10k a 3V3 lo mantiene alto en
  // reset (strapping). GPIO9 queda reservado para el boton BOOT.
}

void setChannel(uint8_t channel, bool on) {
  if (channel >= kChannelCount) return;
  const uint8_t level = (on == kLedActiveHigh) ? HIGH : LOW;
  digitalWrite(kChannelPins[channel], level);
}

void setAllChannels(bool on) {
  for (uint8_t i = 0; i < kChannelCount; ++i) {
    setChannel(i, on);
  }
}

void setStatusLed(bool on) {
  const uint8_t level = (on == kStatusLedActiveLow) ? LOW : HIGH;
  digitalWrite(kStatusLedPin, level);
}

bool isConfigButtonPressed() {
  return digitalRead(kSwitchPin) == LOW;  // activo a nivel bajo
}

bool detectConfigButtonAtBoot() {
  if (!isConfigButtonPressed()) return false;

  // Espera acotada durante la inicializacion: exige pulsacion estable
  // durante toda la ventana de antirrebote (evita falsos positivos por ruido).
  const uint32_t start = millis();
  while ((millis() - start) < kConfigButtonDebounceMs) {
    if (!isConfigButtonPressed()) return false;
  }
  return true;
}

bool readDccInput() {
  return digitalRead(kDccInputPin) == HIGH;
}

}  // namespace hardware
