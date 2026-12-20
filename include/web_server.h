// ============================================================================
// web_server.h - Punto de acceso WiFi + servidor web de configuracion (H5)
//
// Solo se inicia en modo CONFIG (pulsador mantenido al arrancar). Publica una
// unica pagina movil embebida (web_ui.h) y una API JSON:
//   GET  /                 -> pagina de configuracion
//   GET  /api/status       -> estado completo (LED, comunicaciones, config)
//   POST /api/test?ch=1..8&state=on|off|blink -> prueba manual de un canal
//   POST /api/config       -> validar, guardar en NVS y aplicar en caliente
//   POST /api/reset        -> restaurar valores predeterminados y aplicar
//   POST /api/reboot       -> reiniciar el dispositivo (sale de CONFIG)
//
// El AP usa el mismo canal de radio que ESP-NOW (cfg.radioChannel) para que
// la interfaz web no interfiera con la recepcion inalambrica.
// ============================================================================

#pragma once

#include <cstdint>

#include <ilum_config.h>

#include "lighting_manager.h"

namespace web_server {

constexpr const char* kApSsidPrefix = "ILUM-";  // + 4 hex de la MAC
constexpr const char* kApPassword = "ilum1234";  // WPA2 (min. 8 caracteres)
constexpr const char* kApIp = "192.168.4.1";

// Inicia el AP y el servidor web. Debe llamarse solo en estado CONFIG.
// lighting debe permanecer valido mientras el servidor este activo.
void begin(const ilum::ConfigData& cfg, lighting::LightingManager& lighting,
           uint32_t nowMs);

// Procesa peticiones HTTP pendientes y reinicios diferidos. Llamar en loop()
// mientras la FSM este en estado CONFIG.
void update(uint32_t nowMs);

}  // namespace web_server
