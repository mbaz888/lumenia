// ============================================================================
// diagnostics.h - Registro de eventos y contadores de diagnostico
//
// Buffer circular estatico (sin asignacion dinamica). Las funciones de
// registro NO son seguras desde ISR: llamarlas solo desde loop()/setup().
// ============================================================================

#pragma once

#include <cstddef>
#include <cstdint>

namespace diagnostics {

enum class Level : uint8_t {
  kDebug = 0,
  kInfo,
  kWarn,
  kError,
};

constexpr size_t kMaxEvents = 24;
constexpr size_t kMessageLength = 60;  // incluye terminador '\0'

struct Event {
  uint32_t timeMs;                 // millis() al registrar
  uint32_t sequence;               // numero de evento desde el arranque
  Level level;
  char message[kMessageLength];    // texto ya formateado
};

// Contadores acumulados desde el arranque. Los modulos los incrementan.
struct Stats {
  uint32_t dccPackets = 0;        // tramas DCC validas recibidas
  uint32_t dccErrors = 0;         // errores de decodificacion DCC
  uint32_t espnowReceived = 0;    // mensajes ESP-NOW recibidos
  uint32_t espnowRejected = 0;    // rechazados por formato/CRC/validacion
  uint32_t espnowUnauthorized = 0;// rechazados por MAC no autorizada
  uint32_t espnowAnnounces = 0;   // ANNOUNCE (registro) enviados al root
  uint32_t espnowHeartbeats = 0;  // HEARTBEAT (latido) enviados al root
  uint32_t configLoadErrors = 0;  // configuraciones NVS invalidas detectadas
  uint32_t configSaves = 0;       // escrituras correctas en NVS
  uint32_t loopIterations = 0;    // iteraciones completadas de loop()
  uint32_t loopMaxUs = 0;         // maxima duracion observada entre loop()s
};

// Inicializa el modulo (limpia buffer y contadores). Llamar tras Serial.begin.
void begin();

// Registra un evento ya formateado.
void log(Level level, const char* message);

// Registra un evento formateado estilo printf (trunca si no cabe).
void logf(Level level, const char* format, ...)
    __attribute__((format(printf, 2, 3)));

// Vuelca al puerto serie el buffer de eventos y los contadores.
void dumpToSerial();

// Numero total de eventos registrados (puede superar kMaxEvents).
uint32_t totalEvents();

// Numero de eventos disponibles actualmente en el buffer circular.
size_t storedEvents();

// Acceso indexado de mas antiguo (0) a mas reciente (storedEvents()-1).
// Devuelve nullptr si el indice no es valido.
const Event* eventAt(size_t indexOldestFirst);

// Contadores acumulados.
Stats& stats();

// Letra identificativa del nivel (D/I/W/E).
char levelLetter(Level level);

// Nombre completo del nivel ("DEBUG", "INFO", "WARN", "ERROR").
const char* levelName(Level level);

}  // namespace diagnostics
