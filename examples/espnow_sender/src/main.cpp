// ============================================================================
// Emisor ESP-NOW de pruebas que simula el NODO ROOT (protocolo v2).
//
// Muestra su MAC por USB CDC (registrarla como "MAC del nodo root" en el
// nodo de iluminacion) y envia:
//   - SET_CHANNEL ON para los IDs globales 1..8 (uno cada 1,5 s)
//   - SET_BRIGHTNESS para IDs 1..8 (brillo 30 %, 100 % y 50 % con/sin fader)
//   - SET_CHANNEL BLINK para IDs 1..8
//   - GET_INFO
//   - SEQ_CONTROL (saltar al paso 1, iniciar y detener la secuencia del nodo;
//     requiere una secuencia guardada en el nodo)
//   - SET_CHANNEL OFF para IDs 1..8
// Recibe y muestra los ANNOUNCE (registro en la malla) y HEARTBEAT (latido)
// de los nodos hijos (numeracion: firstChannelId).
// Canal de radio: 1 (ilum::kRadioChannel).
// ============================================================================

#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

#include <espnow_protocol.h>

namespace {

constexpr uint32_t kStepIntervalMs = 1500;
const uint8_t kBroadcastMac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

bool g_ready = false;
size_t g_stepIndex = 0;
uint16_t g_sequence = 0;
uint32_t g_lastStepMs = 0;

// Ultimo ANNOUNCE/HEARTBEAT recibido (se imprime desde loop()).
volatile bool g_rxPending = false;
uint8_t g_rxType = 0;
uint8_t g_rxMac[6] = {0};
uint16_t g_rxFirst = 0;
uint8_t g_rxCount = 0;
uint16_t g_rxSeq = 0;

void onRecv(const esp_now_recv_info_t* info, const uint8_t* data,
            int data_len) {
  if (info == nullptr || info->src_addr == nullptr) return;
  espnow_proto::Message msg{};
  if (espnow_proto::decode(data, static_cast<size_t>(data_len), msg) !=
      espnow_proto::DecodeStatus::kOk) {
    return;
  }
  if (msg.type == espnow_proto::kTypeAnnounce ||
      msg.type == espnow_proto::kTypeHeartbeat) {
    memcpy(g_rxMac, info->src_addr, 6);
    g_rxType = msg.type;
    g_rxFirst = espnow_proto::channelIdFromData(msg);
    g_rxCount = espnow_proto::countFromData(msg);
    g_rxSeq = msg.sequence;
    g_rxPending = true;
  }
}

void sendSetChannel(uint16_t channelId, espnow_proto::Action action) {
  espnow_proto::Message msg{};
  espnow_proto::buildSetChannel(msg, channelId, action, ++g_sequence);
  const esp_err_t err =
      esp_now_send(kBroadcastMac, reinterpret_cast<const uint8_t*>(&msg),
                   sizeof(msg));
  Serial.printf("[seq %u] SET_CHANNEL id=%u action=%u -> %s\n", msg.sequence,
                static_cast<unsigned>(channelId),
                static_cast<unsigned>(action),
                (err == ESP_OK) ? "enviada" : esp_err_to_name(err));
}

void sendSetBrightness(uint16_t channelId, uint8_t percent, uint8_t fadeCode) {
  espnow_proto::Message msg{};
  espnow_proto::buildSetBrightness(msg, channelId, percent, fadeCode,
                                   ++g_sequence);
  const esp_err_t err =
      esp_now_send(kBroadcastMac, reinterpret_cast<const uint8_t*>(&msg),
                   sizeof(msg));
  Serial.printf("[seq %u] SET_BRIGHTNESS id=%u brillo=%u fadeCode=%u -> %s\n",
                msg.sequence, static_cast<unsigned>(channelId),
                static_cast<unsigned>(percent),
                static_cast<unsigned>(fadeCode),
                (err == ESP_OK) ? "enviada" : esp_err_to_name(err));
}

void sendSequenceControl(uint8_t op, uint8_t step) {
  espnow_proto::Message msg{};
  espnow_proto::buildSequenceControl(msg, op, step, ++g_sequence);
  const esp_err_t err =
      esp_now_send(kBroadcastMac, reinterpret_cast<const uint8_t*>(&msg),
                   sizeof(msg));
  Serial.printf("[seq %u] SEQ_CONTROL op=%u paso=%u -> %s\n", msg.sequence,
                static_cast<unsigned>(op), static_cast<unsigned>(step),
                (err == ESP_OK) ? "enviada" : esp_err_to_name(err));
}

void sendGetInfo() {
  espnow_proto::Message msg{};
  espnow_proto::buildGetInfo(msg, ++g_sequence);
  const esp_err_t err =
      esp_now_send(kBroadcastMac, reinterpret_cast<const uint8_t*>(&msg),
                   sizeof(msg));
  Serial.printf("[seq %u] GET_INFO -> %s\n", msg.sequence,
                (err == ESP_OK) ? "enviada" : esp_err_to_name(err));
}

}  // namespace

void setup() {
  Serial.begin(115200);
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();

  esp_wifi_set_channel(ilum::kRadioChannel, WIFI_SECOND_CHAN_NONE);

  Serial.println();
  Serial.println(F("=== Emisor ESP-NOW de pruebas (nodo root) ==="));
  Serial.printf("MAC root   : %s\n", WiFi.macAddress().c_str());
  Serial.printf("Canal radio: %u\n",
                static_cast<unsigned>(ilum::kRadioChannel));

  if (esp_now_init() != ESP_OK) {
    Serial.println(F("ERROR: esp_now_init fallo"));
    return;
  }
  esp_now_register_recv_cb(&onRecv);

  esp_now_peer_info_t peer{};
  memcpy(peer.peer_addr, kBroadcastMac, 6);
  peer.channel = 0;
  peer.ifidx = WIFI_IF_STA;
  peer.encrypt = false;
  if (esp_now_add_peer(&peer) != ESP_OK) {
    Serial.println(F("ERROR: no se pudo anadir el peer broadcast"));
    return;
  }

  g_ready = true;
  g_lastStepMs = millis() - kStepIntervalMs;
}

void loop() {
  if (!g_ready) return;

  if (g_rxPending) {
    g_rxPending = false;
    const char* kind = (g_rxType == espnow_proto::kTypeAnnounce)
                           ? "ANNOUNCE (registro)"
                           : "HEARTBEAT (latido)";
    Serial.printf("%s de %02X:%02X:%02X:%02X:%02X:%02X: "
                  "firstChannelId=%u count=%u (seq %u)\n",
                  kind, g_rxMac[0], g_rxMac[1], g_rxMac[2], g_rxMac[3],
                  g_rxMac[4], g_rxMac[5],
                  static_cast<unsigned>(g_rxFirst),
                  static_cast<unsigned>(g_rxCount),
                  static_cast<unsigned>(g_rxSeq));
  }

  const uint32_t now = millis();
  if ((now - g_lastStepMs) < kStepIntervalMs) return;
  g_lastStepMs = now;

  switch (g_stepIndex) {
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
    case 7:
      // IDs globales 1..8 -> ON (con el fader configurado del canal)
      sendSetChannel(static_cast<uint16_t>(g_stepIndex + 1),
                     espnow_proto::kActionOn);
      break;
    case 8:
      // Brillo 30 % en todos los canales con fader de 1 s (code 10).
      for (uint16_t id = 1; id <= 8; ++id) {
        sendSetBrightness(id, 30, 10);
      }
      break;
    case 9:
      // Brillo 100 % instantaneo (code 255).
      for (uint16_t id = 1; id <= 8; ++id) {
        sendSetBrightness(id, 100, 255);
      }
      break;
    case 10:
      // Todos a parpadeo y peticion de numeracion.
      for (uint16_t id = 1; id <= 8; ++id) {
        sendSetChannel(id, espnow_proto::kActionBlink);
      }
      sendGetInfo();
      break;
    case 11:
      // Saltar al paso 1 de la secuencia configurada en el nodo (si existe).
      sendSequenceControl(espnow_proto::kSeqOpJump, 1);
      break;
    case 12:
      // Iniciar la secuencia desde el paso 0.
      sendSequenceControl(espnow_proto::kSeqOpStart, 0);
      break;
    case 13:
      // Detener la secuencia y apagar todos los canales.
      sendSequenceControl(espnow_proto::kSeqOpStop, 0);
      for (uint16_t id = 1; id <= 8; ++id) {
        sendSetChannel(id, espnow_proto::kActionOff);
      }
      break;
    default:
      break;
  }

  g_stepIndex = (g_stepIndex + 1) % 14;
}
