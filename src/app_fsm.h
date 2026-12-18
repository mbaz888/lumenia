// ============================================================================
// app_fsm.h - Maquina de estados de la aplicacion
//
// Estados: INIT -> NORMAL | CONFIG | RECOVERY
//          RECOVERY -> NORMAL (tras cargar valores predeterminados)
// ============================================================================

#pragma once

#include <cstdint>

enum class AppState : uint8_t {
  kInit = 0,      // Inicializacion en curso (setup)
  kNormal,        // Funcionamiento normal
  kConfig,        // Modo configuracion (servidor web en H5)
  kRecovery,      // Recuperacion ante configuracion invalida
};

const char* appStateName(AppState state);

class AppFsm {
 public:
  AppState state() const { return state_; }

  // Realiza y registra la transicion de estado.
  void transitionTo(AppState next);

 private:
  AppState state_ = AppState::kInit;
};
