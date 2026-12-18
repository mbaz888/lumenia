// ============================================================================
// diagnostics.cpp - Implementacion del buffer circular y salida por USB CDC.
// ============================================================================

#include "diagnostics.h"

#include <Arduino.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace diagnostics {

namespace {

Event g_events[kMaxEvents];
size_t g_head = 0;         // indice del siguiente hueco a escribir
uint32_t g_totalEvents = 0; // total historico (no se satura)
Stats g_stats;

size_t storedCount() {
  return (g_totalEvents < kMaxEvents) ? static_cast<size_t>(g_totalEvents)
                                      : kMaxEvents;
}

}  // namespace

void begin() {
  g_head = 0;
  g_totalEvents = 0;
  std::memset(g_events, 0, sizeof(g_events));
  g_stats = Stats{};
}

void log(Level level, const char* message) {
  Event& slot = g_events[g_head];
  slot.timeMs = millis();
  slot.sequence = g_totalEvents;
  slot.level = level;
  std::snprintf(slot.message, sizeof(slot.message), "%s",
                (message != nullptr) ? message : "");

  g_head = (g_head + 1) % kMaxEvents;
  ++g_totalEvents;

  // Eco inmediato a la consola USB para observacion en banco.
  Serial.printf("[%8lu ms] %c: %s\n", static_cast<unsigned long>(slot.timeMs),
                levelLetter(level), slot.message);
}

void logf(Level level, const char* format, ...) {
  char buffer[kMessageLength];
  va_list args;
  va_start(args, format);
  std::vsnprintf(buffer, sizeof(buffer), format, args);
  va_end(args);
  log(level, buffer);
}

void dumpToSerial() {
  Serial.println(F("---- Diagnostico: eventos ----"));
  const size_t count = storedCount();
  for (size_t i = 0; i < count; ++i) {
    const Event* e = eventAt(i);
    if (e == nullptr) continue;
    Serial.printf("#%lu [%8lu ms] %c: %s\n",
                  static_cast<unsigned long>(e->sequence),
                  static_cast<unsigned long>(e->timeMs),
                  levelLetter(e->level), e->message);
  }
  Serial.printf("---- Contadores: dccOk=%lu dccErr=%lu espRx=%lu espRej=%lu "
                "espUnauth=%lu espAnn=%lu espHb=%lu cfgErr=%lu cfgSav=%lu "
                "loops=%lu loopMaxUs=%lu ----\n",
                static_cast<unsigned long>(g_stats.dccPackets),
                static_cast<unsigned long>(g_stats.dccErrors),
                static_cast<unsigned long>(g_stats.espnowReceived),
                static_cast<unsigned long>(g_stats.espnowRejected),
                static_cast<unsigned long>(g_stats.espnowUnauthorized),
                static_cast<unsigned long>(g_stats.espnowAnnounces),
                static_cast<unsigned long>(g_stats.espnowHeartbeats),
                static_cast<unsigned long>(g_stats.configLoadErrors),
                static_cast<unsigned long>(g_stats.configSaves),
                static_cast<unsigned long>(g_stats.loopIterations),
                static_cast<unsigned long>(g_stats.loopMaxUs));
}

uint32_t totalEvents() { return g_totalEvents; }

size_t storedEvents() { return storedCount(); }

const Event* eventAt(size_t indexOldestFirst) {
  const size_t count = storedCount();
  if (indexOldestFirst >= count) return nullptr;
  size_t start;
  if (g_totalEvents < kMaxEvents) {
    start = 0;
  } else {
    start = g_head;  // cuando el buffer esta lleno, el mas antiguo esta en head
  }
  return &g_events[(start + indexOldestFirst) % kMaxEvents];
}

Stats& stats() { return g_stats; }

char levelLetter(Level level) {
  switch (level) {
    case Level::kDebug: return 'D';
    case Level::kInfo:  return 'I';
    case Level::kWarn:  return 'W';
    case Level::kError: return 'E';
  }
  return '?';
}

const char* levelName(Level level) {
  switch (level) {
    case Level::kDebug: return "DEBUG";
    case Level::kInfo:  return "INFO";
    case Level::kWarn:  return "WARN";
    case Level::kError: return "ERROR";
  }
  return "UNKNOWN";
}

}  // namespace diagnostics
