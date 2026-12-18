// ============================================================================
// lighting_manager.h - Control de los 8 canales de iluminacion (logica pura)
//
// Sin dependencias de Arduino: la salida se expone como mascara de bits y la
// aplicacion a GPIO la realiza la capa Hardware. Las fuentes de comandos
// (DCC, ESP-NOW, web) solo llaman a setCommand(); el modulo no conoce ninguna
// comunicacion.
//
// Comandos absolutos por canal (ultimo comando recibido gana):
//   kOff   -> apagado
//   kOn    -> encendido segun el comportamiento configurado del canal
//             (fijo o parpadeo)
//   kBlink -> parpadeo forzado (usa blinkPeriodMs del canal)
//
// Puntos de extension futuros (secuencias aleatorias, simulacion de presencia,
// encendido/apagado progresivo): anadir comandos/efectos en updateChannel()
// manteniendo la misma interfaz tick()/outputMask().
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
  kBench = 4,  // secuencia de banco (entorno PlatformIO "bench")
};

const char* commandName(Command command);
const char* sourceName(Source source);

class LightingManager {
 public:
  // Inicializa el estado: todos los canales apagados y sin comando.
  // Copia de la configuracion solo los parametros propios del modulo
  // (comportamiento y periodo de parpadeo de cada canal).
  void begin(const ilum::ConfigData& cfg, uint32_t nowMs);

  // Actualiza comportamiento/periodo desde la configuracion sin alterar los
  // comandos ni el estado encendido/apagado de los canales.
  void applyConfig(const ilum::ConfigData& cfg);

  // Aplica un comando absoluto a un canal (0..7 = CN_LED1..CN_LED8).
  // El parametro nowMs se usa para iniciar la fase de parpadeo.
  void setCommand(uint8_t channel, Command command, Source source,
                  uint32_t nowMs);

  // Actualiza las salidas segun el tiempo actual y devuelve la mascara de
  // bits de canales encendidos (bit 0 = canal 1 ... bit 7 = canal 8).
  // No bloqueante: se llama en cada iteracion de loop().
  uint8_t tick(uint32_t nowMs);

  // Consulta del estado interno de un canal.
  Command command(uint8_t channel) const;
  Source source(uint8_t channel) const;
  bool outputOn(uint8_t channel) const;

  // Mascara de salidas calculada en el ultimo tick().
  uint8_t outputMask() const { return outputMask_; }

 private:
  struct ChannelState {
    Command command = Command::kOff;
    Source source = Source::kNone;
    bool output = false;
    uint32_t blinkStartMs = 0;
    uint8_t behavior = ilum::kBehaviorSteady;
    uint16_t blinkPeriodMs = ilum::kDefaultBlinkPeriodMs;
  };

  // Evalua la salida de un canal en el instante nowMs.
  static bool evaluateOutput(const ChannelState& state, uint32_t nowMs);

  ChannelState channels_[ilum::kChannelCount];
  uint8_t outputMask_ = 0;
};

}  // namespace lighting
