// ============================================================================
// bench_test.h - Secuencia de verificacion en banco de las 8 salidas LED
//
// Solo se compila cuando se define LIGHTING_BENCH_TEST (entorno PlatformIO
// "bench"). No forma parte del firmware de produccion.
// ============================================================================

#pragma once

#include <cstdint>

#include "lighting_manager.h"

namespace bench_test {

// Inicia la secuencia (todos los canales apagados).
void begin(lighting::LightingManager& lighting, uint32_t nowMs);

// Avanza la secuencia de forma no bloqueante.
void tick(lighting::LightingManager& lighting, uint32_t nowMs);

}  // namespace bench_test
