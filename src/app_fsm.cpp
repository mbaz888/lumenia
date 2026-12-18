// ============================================================================
// app_fsm.cpp - Implementacion de la maquina de estados.
// ============================================================================

#include "app_fsm.h"

#include "diagnostics.h"

const char* appStateName(AppState state) {
  switch (state) {
    case AppState::kInit:     return "INIT";
    case AppState::kNormal:   return "NORMAL";
    case AppState::kConfig:   return "CONFIG";
    case AppState::kRecovery: return "RECOVERY";
  }
  return "DESCONOCIDO";
}

void AppFsm::transitionTo(AppState next) {
  if (next == state_) return;
  diagnostics::logf(diagnostics::Level::kInfo, "[FSM] %s -> %s",
                    appStateName(state_), appStateName(next));
  state_ = next;
}
