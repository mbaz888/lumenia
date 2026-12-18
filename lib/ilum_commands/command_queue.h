// ============================================================================
// command_queue.h - Cola de comandos de iluminacion (SPSC, 16 elementos)
// ============================================================================

#pragma once

#include "command.h"
#include "spsc_ring.h"

namespace commands {

using CommandQueue = SpscRing<Command, 16>;

}  // namespace commands
