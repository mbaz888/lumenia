// ============================================================================
// espnow_manager.h - Nodo hijo ESP-NOW de una malla en estrella con nodo root
//
// Activo solo si cfg.linkMode == ilum::kLinkModeEspNow (modos excluyentes).
// Protocolo: docs/PROTOCOLO.md (lib/ilum_espnow/espnow_protocol.h v2).
//   - El root distribuye los comandos SET_CHANNEL a todos los nodos hijos.
//   - El nodo hijo conoce cfg.rootMac, se registra en la malla al arrancar
//     (ANNOUNCE con firstChannelId + 8 canales), al cambiar la configuracion
//     y al recibir GET_INFO; y mantiene su estado vivo con HEARTBEAT cada
//     kHeartbeatIntervalMs.
//   - Solo se aceptan tramas cuya MAC origen sea cfg.rootMac.
//   - SET_CHANNEL: ID global firstChannelId..+7 -> canal local; acciones
//     OFF/ON/BLINK. Los IDs de otros nodos hijos se ignoran en silencio.
//
// El callback de recepcion (tarea WiFi) solo copia la trama a un anillo SPSC;
// toda validacion y encolado ocurre en update() dentro de loop().
// Canal de radio fijo: ilum::kRadioChannel (1).
// ============================================================================

#pragma once

#include <cstdint>

#include <ilum_config.h>

#include "command_queue.h"

namespace espnow_manager {

// Sin mensajes validos del root durante este tiempo se registra un aviso
// (D7: el estado de iluminacion se conserva).
constexpr uint32_t kActivityTimeoutMs = 60000;

// Periodo del latido HEARTBEAT que mantiene vivo al nodo hijo en la malla.
constexpr uint32_t kHeartbeatIntervalMs = 5000;

// Inicializa el modulo. Arranca ESP-NOW solo en modo ESP-NOW.
// queue no puede ser nullptr.
void begin(const ilum::ConfigData& cfg, commands::CommandQueue* queue);

// Aplica una configuracion nueva en caliente (modo, root MAC, firstChannelId).
void applyConfig(const ilum::ConfigData& cfg);

// Debe llamarse en cada iteracion de loop().
void update(uint32_t nowMs);

bool isEnabled();
bool isActivityPresent();
uint32_t lastMessageMs();

}  // namespace espnow_manager
