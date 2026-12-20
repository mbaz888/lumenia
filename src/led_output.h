// ============================================================================
// led_output.h - Etapa de salida seleccionable: LEDs directos o tira WS2812B
//
// Convierte la mascara de canales del LightingManager en senales fisicas:
//   - kLedModeDirect: 8 salidas GPIO (MOSFET low-side, CN_LED1..CN_LED8).
//   - kLedModeWs2812: tira WS2812B de 8 LEDs en GPIO1 (un LED por canal,
//     blanco fijo); las salidas MOSFET directas permanecen apagadas.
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

// Refleja la mascara de canales encendidos (bit i = canal i+1) en la salida
// activa. No escribe si la mascara y el modo no han cambiado.
void applyMask(uint8_t mask);

}  // namespace led_output
