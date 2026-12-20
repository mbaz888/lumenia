// ============================================================================
// espnow_manager.cpp - Implementacion del nodo ESP-NOW (core 3.x / IDF 5.x)
// ============================================================================

#include "espnow_manager.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

#include <cstring>

#include <espnow_protocol.h>
#include <spsc_ring.h>

#include "diagnostics.h"

// El protocolo usa los mismos valores numericos que lighting::Command.
static_assert(static_cast<uint8_t>(espnow_proto::kActionOff) ==
                  static_cast<uint8_t>(lighting::Command::kOff),
              "kActionOff debe coincidir con lighting::Command::kOff");
static_assert(static_cast<uint8_t>(espnow_proto::kActionOn) ==
                  static_cast<uint8_t>(lighting::Command::kOn),
              "kActionOn debe coincidir con lighting::Command::kOn");
static_assert(static_cast<uint8_t>(espnow_proto::kActionBlink) ==
                  static_cast<uint8_t>(lighting::Command::kBlink),
              "kActionBlink debe coincidir con lighting::Command::kBlink");

namespace espnow_manager {

namespace {

constexpr uint32_t kRejectLogIntervalMs = 5000;
constexpr uint8_t kMaxRawLength = 16;
constexpr uint8_t kOversizeLen = 0xFF;
constexpr uint32_t kRawRingCapacity = 8;

struct RawFrame {
  uint8_t mac[6];
  uint8_t len;  // kOversizeLen si la longitud recibida estaba fuera de rango
  uint8_t data[kMaxRawLength];
};

commands::SpscRing<RawFrame, kRawRingCapacity> g_frames;
ilum::ConfigData g_cfg{};
commands::CommandQueue* g_queue = nullptr;
bool g_started = false;
bool g_activity = false;
bool g_everValid = false;
uint32_t g_lastValidMs = 0;
uint32_t g_lastDropSeen = 0;
uint32_t g_lastRejectLogMs = 0;
bool g_hasRejectLog = false;
uint32_t g_lastHeartbeatMs = 0;
bool g_announceImmediately = false;
bool g_txErrorLogged = false;
uint16_t g_txSequence = 0;

// Callback de ESP-NOW (tarea WiFi): trabajo minimo, sin Serial ni bloqueos.
void onEspNowReceive(const esp_now_recv_info_t* info, const uint8_t* data,
                     int data_len) {
  if (info == nullptr || info->src_addr == nullptr) return;

  RawFrame frame{};
  std::memcpy(frame.mac, info->src_addr, 6);
  if (data == nullptr || data_len < 0 ||
      data_len > static_cast<int>(kMaxRawLength)) {
    frame.len = kOversizeLen;
  } else {
    frame.len = static_cast<uint8_t>(data_len);
    if (data_len > 0) {
      std::memcpy(frame.data, data, static_cast<size_t>(data_len));
    }
  }
  g_frames.push(frame);  // si el anillo esta lleno se incrementa dropped()
}

void maybeLogReject(uint32_t nowMs, const char* reason, const uint8_t* mac) {
  if (g_hasRejectLog && (nowMs - g_lastRejectLogMs) < kRejectLogIntervalMs) {
    return;
  }
  g_lastRejectLogMs = nowMs;
  g_hasRejectLog = true;
  if (mac != nullptr) {
    diagnostics::logf(diagnostics::Level::kWarn,
                      "[ESPNOW] rechazada (%s) de %02X:%02X:%02X:%02X:%02X:%02X",
                      reason, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  } else {
    diagnostics::logf(diagnostics::Level::kWarn,
                      "[ESPNOW] rechazada (%s)", reason);
  }
}

void markActivity(uint32_t nowMs) {
  g_lastValidMs = nowMs;
  if (!g_activity) {
    g_activity = true;
    if (g_everValid) {
      diagnostics::log(diagnostics::Level::kInfo,
                       "[ESPNOW] Actividad restaurada");
    } else {
      diagnostics::log(diagnostics::Level::kInfo,
                       "[ESPNOW] Mensajes del nodo root recibidos");
      g_everValid = true;
    }
  }
}

bool addRootPeer() {
  esp_now_del_peer(g_cfg.rootMac);  // por si estaba registrado con otra MAC
  esp_now_peer_info_t peer{};
  std::memcpy(peer.peer_addr, g_cfg.rootMac, 6);
  peer.channel = 0;  // usar el canal actual
  peer.ifidx = (WiFi.getMode() & WIFI_MODE_STA) ? WIFI_IF_STA : WIFI_IF_AP;
  peer.encrypt = false;
  const esp_err_t err = esp_now_add_peer(&peer);
  if (err != ESP_OK) {
    diagnostics::logf(diagnostics::Level::kWarn,
                      "[ESPNOW] No se pudo registrar peer root (%s)",
                      esp_err_to_name(err));
    return false;
  }
  return true;
}

// Registro en la malla: ANNOUNCE con la numeracion del nodo hijo.
void sendAnnounce() {
  if (!g_started) return;

  espnow_proto::Message msg{};
  espnow_proto::buildAnnounce(msg, g_cfg.firstChannelId, ilum::kChannelCount,
                              ++g_txSequence);
  const esp_err_t err =
      esp_now_send(g_cfg.rootMac, reinterpret_cast<const uint8_t*>(&msg),
                   sizeof(msg));
  if (err == ESP_OK) {
    diagnostics::stats().espnowAnnounces++;
    g_txErrorLogged = false;
    diagnostics::log(diagnostics::Level::kInfo,
                     "[ESPNOW] ANNOUNCE (registro) enviado al root");
  } else if (!g_txErrorLogged) {
    g_txErrorLogged = true;
    diagnostics::logf(diagnostics::Level::kWarn,
                      "[ESPNOW] Envio ANNOUNCE fallo (%s)",
                      esp_err_to_name(err));
  }
}

// Latido periodico que mantiene vivo al nodo hijo en la malla.
void sendHeartbeat(uint32_t nowMs) {
  if (!g_started) return;
  g_lastHeartbeatMs = nowMs;

  espnow_proto::Message msg{};
  espnow_proto::buildHeartbeat(msg, g_cfg.firstChannelId, ilum::kChannelCount,
                               ++g_txSequence);
  const esp_err_t err =
      esp_now_send(g_cfg.rootMac, reinterpret_cast<const uint8_t*>(&msg),
                   sizeof(msg));
  if (err == ESP_OK) {
    diagnostics::stats().espnowHeartbeats++;
    g_txErrorLogged = false;
  } else if (!g_txErrorLogged) {
    g_txErrorLogged = true;
    diagnostics::logf(diagnostics::Level::kWarn,
                      "[ESPNOW] Envio HEARTBEAT fallo (%s)",
                      esp_err_to_name(err));
  }
}

void handleFrame(const RawFrame& frame, uint32_t nowMs) {
  diagnostics::Stats& stats = diagnostics::stats();
  stats.espnowReceived++;

  espnow_proto::Message msg{};
  espnow_proto::DecodeStatus status = espnow_proto::DecodeStatus::kBadSize;
  if (frame.len != kOversizeLen) {
    status = espnow_proto::decode(frame.data, frame.len, msg);
  }
  if (status != espnow_proto::DecodeStatus::kOk) {
    stats.espnowRejected++;
    maybeLogReject(nowMs, espnow_proto::decodeStatusName(status), frame.mac);
    return;
  }

  // Unica MAC autorizada: el nodo root configurado (todos sus canales
  // estan permitidos).
  if (!espnow_proto::isAuthorizedRoot(g_cfg, frame.mac)) {
    stats.espnowUnauthorized++;
    maybeLogReject(nowMs, "MAC no es el nodo root", frame.mac);
    return;
  }

  switch (msg.type) {
    case espnow_proto::kTypeSetChannel: {
      const uint16_t channelId = espnow_proto::channelIdFromData(msg);
      const uint8_t actionRaw = espnow_proto::actionFromData(msg);
      const uint8_t fadeCode = espnow_proto::fadeCodeFromData(msg);

      commands::Command cmd{};
      if (!commands::mapEspNowChannel(g_cfg, channelId, actionRaw, fadeCode,
                                      cmd)) {
        // ID de canal de otro nodo: se ignora en silencio (trafico normal si
        // el root usa difusion con numeracion global).
        return;
      }
      if (g_queue == nullptr || !g_queue->push(cmd)) {
        stats.espnowRejected++;
        maybeLogReject(nowMs, "cola de comandos llena", frame.mac);
        return;
      }
      markActivity(nowMs);
      return;
    }

    case espnow_proto::kTypeSetBrightness: {
      const uint16_t channelId = espnow_proto::channelIdFromData(msg);
      const uint8_t brightness = espnow_proto::brightnessFromData(msg);
      const uint8_t fadeCode = espnow_proto::fadeCodeFromData(msg);

      commands::Command cmd{};
      if (!commands::mapEspNowBrightness(g_cfg, channelId, brightness, fadeCode,
                                         cmd)) {
        return;  // ID de otro nodo
      }
      if (g_queue == nullptr || !g_queue->push(cmd)) {
        stats.espnowRejected++;
        maybeLogReject(nowMs, "cola de comandos llena", frame.mac);
        return;
      }
      markActivity(nowMs);
      return;
    }

    case espnow_proto::kTypeSeqControl: {
      commands::Command cmd{};
      cmd.kind = commands::Kind::kSequence;
      cmd.source = lighting::Source::kEspNow;
      cmd.sequenceOp = espnow_proto::seqOpFromData(msg);
      cmd.sequenceStep = espnow_proto::seqStepFromData(msg);
      if (g_queue == nullptr || !g_queue->push(cmd)) {
        stats.espnowRejected++;
        maybeLogReject(nowMs, "cola de comandos llena", frame.mac);
        return;
      }
      markActivity(nowMs);
      return;
    }

    case espnow_proto::kTypeGetInfo:
      // El root pide la numeracion: responder con ANNOUNCE inmediato.
      sendAnnounce();
      markActivity(nowMs);
      return;

    default:
      // ANNOUNCE u otros tipos no esperados por un nodo.
      stats.espnowRejected++;
      maybeLogReject(nowMs, "tipo no esperado", frame.mac);
      return;
  }
}

void startReceiver() {
  if (g_started) return;

  // Si WiFi ya esta activo (p. ej. AP de configuracion), se conserva su modo
  // para no cortar el servidor web; solo se fija el canal de radio.
  const bool wifiStartedHere = (WiFi.getMode() == WIFI_MODE_NULL);
  if (wifiStartedHere) {
    WiFi.persistent(false);
    if (!WiFi.mode(WIFI_STA)) {
      diagnostics::log(diagnostics::Level::kError,
                       "[ESPNOW] No se pudo iniciar WiFi en modo STA");
      return;
    }
    WiFi.disconnect();
  }

  esp_err_t err =
      esp_wifi_set_channel(ilum::kRadioChannel, WIFI_SECOND_CHAN_NONE);
  if (err != ESP_OK) {
    diagnostics::logf(diagnostics::Level::kWarn,
                      "[ESPNOW] No se pudo fijar el canal %u (%s)",
                      static_cast<unsigned>(ilum::kRadioChannel),
                      esp_err_to_name(err));
  }

  err = esp_now_init();
  if (err != ESP_OK) {
    diagnostics::logf(diagnostics::Level::kError,
                      "[ESPNOW] esp_now_init fallo (%s)",
                      esp_err_to_name(err));
    if (wifiStartedHere) WiFi.mode(WIFI_OFF);
    return;
  }

  err = esp_now_register_recv_cb(&onEspNowReceive);
  if (err != ESP_OK) {
    diagnostics::logf(diagnostics::Level::kError,
                      "[ESPNOW] register_recv_cb fallo (%s)",
                      esp_err_to_name(err));
    esp_now_deinit();
    if (wifiStartedHere) WiFi.mode(WIFI_OFF);
    return;
  }

  g_frames.reset();
  g_lastDropSeen = 0;
  g_started = true;
  g_activity = false;
  g_everValid = false;
  g_lastValidMs = 0;
  g_hasRejectLog = false;
  g_lastHeartbeatMs = 0;
  g_announceImmediately = true;
  g_txErrorLogged = false;
  g_txSequence = 0;

  addRootPeer();

  diagnostics::logf(diagnostics::Level::kInfo,
                    "[ESPNOW] Nodo hijo iniciado (canal %u, IDs %u..%u)",
                    static_cast<unsigned>(ilum::kRadioChannel),
                    static_cast<unsigned>(g_cfg.firstChannelId),
                    static_cast<unsigned>(g_cfg.firstChannelId +
                                          ilum::kChannelCount - 1));
}

void stopReceiver() {
  if (!g_started) return;
  esp_now_deinit();
  // Si el AP de configuracion esta activo, WiFi debe seguir encendido.
  if ((WiFi.getMode() & WIFI_MODE_AP) == 0) {
    WiFi.mode(WIFI_OFF);
  }
  g_started = false;
  g_activity = false;
  g_announceImmediately = false;
  g_lastHeartbeatMs = 0;
  diagnostics::log(diagnostics::Level::kInfo,
                   "[ESPNOW] Nodo ESP-NOW detenido");
}

}  // namespace

void begin(const ilum::ConfigData& cfg, commands::CommandQueue* queue) {
  g_cfg = cfg;
  g_queue = queue;
  g_frames.reset();
  g_lastDropSeen = 0;
  g_started = false;
  g_activity = false;
  g_everValid = false;
  g_lastValidMs = 0;
  g_hasRejectLog = false;
  g_announceImmediately = false;

  if (cfg.linkMode == ilum::kLinkModeEspNow) {
    startReceiver();
  } else {
    diagnostics::log(diagnostics::Level::kInfo,
                     "[ESPNOW] Desactivado (modo de enlace DCC)");
  }
}

void applyConfig(const ilum::ConfigData& cfg) {
  const bool wasStarted = g_started;
  const uint16_t previousFirstChannelId = g_cfg.firstChannelId;
  uint8_t previousRootMac[6];
  std::memcpy(previousRootMac, g_cfg.rootMac, 6);
  g_cfg = cfg;

  const bool wantEnabled = cfg.linkMode == ilum::kLinkModeEspNow;
  if (wantEnabled && !wasStarted) {
    startReceiver();
  } else if (!wantEnabled && wasStarted) {
    stopReceiver();
  } else if (wantEnabled && wasStarted) {
    const bool rootChanged =
        std::memcmp(previousRootMac, cfg.rootMac, 6) != 0;
    if (rootChanged) {
      addRootPeer();
    }
    if (rootChanged || previousFirstChannelId != cfg.firstChannelId) {
      // Nuevo destino/numeracion: registrarse de nuevo en la malla cuanto antes.
      g_announceImmediately = true;
    }
  }
}

void update(uint32_t nowMs) {
  if (!g_started) return;

  const uint32_t droppedTotal = g_frames.dropped();
  if (droppedTotal != g_lastDropSeen) {
    const uint32_t delta = droppedTotal - g_lastDropSeen;
    g_lastDropSeen = droppedTotal;
    diagnostics::stats().espnowRejected += delta;
    maybeLogReject(nowMs, "cola de recepcion llena", nullptr);
  }

  RawFrame frame;
  uint8_t guard = 0;
  while (guard < kRawRingCapacity && g_frames.pop(frame)) {
    ++guard;
    handleFrame(frame, nowMs);
  }

  // Registro en la malla (arranque, cambio de configuracion o GET_INFO).
  if (g_announceImmediately) {
    g_announceImmediately = false;
    sendAnnounce();
    if (g_lastHeartbeatMs == 0) g_lastHeartbeatMs = nowMs;
  }

  // Latido periodico de estado vivo hacia el nodo root.
  if (g_lastHeartbeatMs == 0 ||
      (nowMs - g_lastHeartbeatMs) >= kHeartbeatIntervalMs) {
    sendHeartbeat(nowMs);
  }

  if (g_activity && (nowMs - g_lastValidMs) > kActivityTimeoutMs) {
    g_activity = false;
    diagnostics::logf(diagnostics::Level::kWarn,
                      "[ESPNOW] sin mensajes > %lu ms; estado conservado",
                      static_cast<unsigned long>(kActivityTimeoutMs));
  }
}

bool isEnabled() { return g_started; }

bool isActivityPresent() { return g_activity; }

uint32_t lastMessageMs() { return g_lastValidMs; }

}  // namespace espnow_manager
