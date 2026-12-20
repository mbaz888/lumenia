// ============================================================================
// led_output.h - Etapa de salida seleccionable: LEDs directos o tira WS2812B
//
// Convierte el brillo (0..100 %) de los 8 canales en senales fisicas:
//   - kLedModeDirect: PWM por software en los 8 GPIO (MOSFET low-side o
//     ULN2803 open-collector, 200 Hz / 100 niveles). El ESP32-C3 solo tiene 6
//     canales LEDC, por eso se usa un timer a 20 kHz con 100 pasos.
//   - kLedModeWs2812: tira WS2812B de 8 LEDs en GPIO2 (un LED por canal,
//     blanco fijo escalado por el brillo).
// ============================================================================

#pragma once

#include <cstdint>

#include <ilum_config.h>

namespace led_output {

// Inicializa la salida segun cfg.ledMode con todos los canales apagados.
void begin(const ilum::ConfigData& cfg);

// Aplica un cambio de configuracion en caliente. Si cambia el modo de control
// apaga la salida anterior, prepara la nueva y fuerza un refresco completo.
void applyConfig(const ilum::ConfigData& cfg);

// Refleja el brillo de cada canal (valores 0..100 %) en la salida activa.
// No escribe si los niveles y el modo no han cambiado.
void applyLevels(const uint8_t levels[ilum::kChannelCount]);

}  // namespace led_output
