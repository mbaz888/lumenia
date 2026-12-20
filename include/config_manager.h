// ============================================================================
// config_manager.h - Persistencia de configuracion en NVS (Preferences)
//
// La validacion y el CRC viven en lib/ilum_config (logica pura).
// Este modulo solo gestiona la carga/escritura en NVS y evita escrituras
// redundantes en flash.
// ============================================================================

#pragma once

#include <ilum_config.h>

namespace config_manager {

enum class LoadResult : uint8_t {
  kLoaded = 0,   // Configuracion valida cargada desde NVS
  kFirstBoot,    // No habia configuracion almacenada (valores por defecto)
  kInvalid,      // Habia configuracion almacenada pero no es valida
};

// Carga la configuracion desde NVS. En caso de primer arranque o configuracion
// invalida deja en RAM los valores predeterminados. No escribe en NVS.
LoadResult load();

// Valida, recalcula el CRC y guarda en NVS si ha cambiado respecto a la
// ultima copia persistida. Devuelve false si la configuracion no es valida
// o falla la escritura.
bool save();

// Borra la configuracion almacenada en NVS (el siguiente arranque sera
// tratado como primer arranque).
bool eraseStored();

// Sustituye la configuracion en RAM por los valores predeterminados
// (no persiste hasta llamar a save()).
void restoreDefaults();

// Configuracion activa en RAM (solo lectura).
const ilum::ConfigData& data();

// Copia mutable para edicion (web/configuracion). Tras modificarla, llamar a
// save() para validar y persistir.
ilum::ConfigData& mutableData();

// Motivo del ultimo fallo de validacion en load() o save().
ilum::ValidationError lastValidationError();

// true si la configuracion en RAM difiere de la ultima persistida.
bool isDirty();

}  // namespace config_manager
