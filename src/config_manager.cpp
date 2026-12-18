// ============================================================================
// config_manager.cpp - Implementacion de la persistencia en NVS.
// ============================================================================

#include "config_manager.h"

#include <Preferences.h>
#include <cstring>

namespace config_manager {

namespace {

constexpr const char* kNamespace = "ilum";
constexpr const char* kKey = "cfg";

ilum::ConfigData g_config;
ilum::ConfigData g_persisted;      // ultima copia conocida en NVS
bool g_hasPersisted = false;
ilum::ValidationError g_lastError = ilum::ValidationError::kNone;

}  // namespace

LoadResult load() {
  // Partimos siempre de valores seguros en RAM.
  ilum::makeDefaults(g_config);
  g_hasPersisted = false;
  g_lastError = ilum::ValidationError::kNone;

  // Se abre en lectura/escritura (sin escribir nada en load()): en el primer
  // arranque evita el error nvs_open NOT_FOUND del modo solo lectura.
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) {
    return LoadResult::kFirstBoot;
  }

  const size_t storedLength = prefs.getBytesLength(kKey);
  if (storedLength == 0) {
    prefs.end();
    return LoadResult::kFirstBoot;  // no hay clave almacenada
  }

  ilum::ConfigData stored{};
  const size_t readLength =
      (storedLength == sizeof(stored))
          ? prefs.getBytes(kKey, &stored, sizeof(stored))
          : 0;
  prefs.end();

  if (storedLength != sizeof(stored) || readLength != sizeof(stored)) {
    g_lastError = ilum::ValidationError::kSize;
    return LoadResult::kInvalid;
  }

  ilum::ValidationError error = ilum::ValidationError::kNone;
  if (!ilum::validate(stored, &error)) {
    g_lastError = error;
    return LoadResult::kInvalid;
  }

  g_config = stored;
  g_persisted = stored;
  g_hasPersisted = true;
  return LoadResult::kLoaded;
}

bool save() {
  // Trabajamos sobre una copia para no dejar el CRC inconsistente si falla.
  ilum::ConfigData candidate = g_config;
  ilum::updateCrc(candidate);

  ilum::ValidationError error = ilum::ValidationError::kNone;
  if (!ilum::validate(candidate, &error)) {
    g_lastError = error;
    return false;
  }

  // Evita escrituras innecesarias en flash si nada ha cambiado.
  if (g_hasPersisted &&
      std::memcmp(&candidate, &g_persisted, sizeof(candidate)) == 0) {
    g_config = candidate;
    return true;
  }

  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) {
    return false;
  }
  const size_t written = prefs.putBytes(kKey, &candidate, sizeof(candidate));
  prefs.end();
  if (written != sizeof(candidate)) {
    return false;
  }

  g_config = candidate;
  g_persisted = candidate;
  g_hasPersisted = true;
  return true;
}

bool eraseStored() {
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) {
    return false;
  }
  const bool ok = prefs.remove(kKey);
  prefs.end();
  g_hasPersisted = false;
  return ok;
}

void restoreDefaults() {
  ilum::makeDefaults(g_config);
}

const ilum::ConfigData& data() { return g_config; }

ilum::ConfigData& mutableData() { return g_config; }

ilum::ValidationError lastValidationError() { return g_lastError; }

bool isDirty() {
  if (!g_hasPersisted) return true;
  return std::memcmp(&g_config, &g_persisted, sizeof(g_config)) != 0;
}

}  // namespace config_manager
