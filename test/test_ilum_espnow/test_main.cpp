// Pruebas unitarias en host (PlatformIO native + Unity) para el protocolo
// ESP-NOW v2 (lib/ilum_espnow/espnow_protocol.h).
// Ejecutar: pio test -e native

#include <unity.h>

#include <cstring>

#include "espnow_protocol.h"

namespace {

constexpr uint8_t kRootMac[6] = {0x24, 0x0A, 0xC4, 0x11, 0x22, 0x33};
constexpr uint8_t kOtherMac[6] = {0x24, 0x0A, 0xC4, 0x99, 0x88, 0x77};

ilum::ConfigData espNowNodeConfig() {
  ilum::ConfigData cfg;
  ilum::makeDefaults(cfg);
  cfg.linkMode = ilum::kLinkModeEspNow;
  std::memcpy(cfg.rootMac, kRootMac, 6);
  cfg.firstChannelId = 21;
  return cfg;
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_crc16_check_value() {
  // Valor de control estandar de CRC-16/CCITT-FALSE.
  const char* data = "123456789";
  TEST_ASSERT_EQUAL_UINT16(0x29B1, espnow_proto::crc16Ccitt(
                                       reinterpret_cast<const uint8_t*>(data),
                                       std::strlen(data)));
}

void test_set_channel_roundtrip() {
  espnow_proto::Message msg{};
  espnow_proto::buildSetChannel(msg, 42, espnow_proto::kActionBlink, 7);
  TEST_ASSERT_EQUAL_UINT8(espnow_proto::kVersion, msg.version);
  TEST_ASSERT_EQUAL_UINT8(espnow_proto::kTypeSetChannel, msg.type);

  espnow_proto::Message decoded{};
  const uint8_t* raw = reinterpret_cast<const uint8_t*>(&msg);
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kOk);
  TEST_ASSERT_EQUAL_UINT16(42, espnow_proto::channelIdFromData(decoded));
  TEST_ASSERT_EQUAL_UINT8(espnow_proto::kActionBlink,
                          espnow_proto::actionFromData(decoded));
  TEST_ASSERT_EQUAL_UINT16(7, decoded.sequence);

  espnow_proto::buildSetChannel(msg, 0x1234, espnow_proto::kActionOn, 8);
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kOk);
  TEST_ASSERT_EQUAL_UINT16(0x1234, espnow_proto::channelIdFromData(decoded));

  // ID maximo posible (canal 65535 de un nodo con firstChannelId 65528).
  espnow_proto::buildSetChannel(msg, 65535, espnow_proto::kActionOff, 9);
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kOk);
  TEST_ASSERT_EQUAL_UINT16(65535, espnow_proto::channelIdFromData(decoded));
  TEST_ASSERT_EQUAL_UINT8(0, espnow_proto::fadeCodeFromData(decoded));

  // Override de fader en data[3].
  espnow_proto::buildSetChannel(msg, 42, espnow_proto::kActionOn, 10, 20);
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kOk);
  TEST_ASSERT_EQUAL_UINT8(20, espnow_proto::fadeCodeFromData(decoded));

  espnow_proto::buildSetChannel(msg, 42, espnow_proto::kActionOn, 11, 255);
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kOk);
  TEST_ASSERT_EQUAL_UINT8(255, espnow_proto::fadeCodeFromData(decoded));
}

void test_set_brightness_roundtrip() {
  espnow_proto::Message msg{};
  espnow_proto::buildSetBrightness(msg, 0x0102, 100, 255, 12);
  TEST_ASSERT_EQUAL_UINT8(espnow_proto::kTypeSetBrightness, msg.type);

  espnow_proto::Message decoded{};
  const uint8_t* raw = reinterpret_cast<const uint8_t*>(&msg);
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kOk);
  TEST_ASSERT_EQUAL_UINT16(0x0102, espnow_proto::channelIdFromData(decoded));
  TEST_ASSERT_EQUAL_UINT8(100, espnow_proto::brightnessFromData(decoded));
  TEST_ASSERT_EQUAL_UINT8(255, espnow_proto::fadeCodeFromData(decoded));
  TEST_ASSERT_EQUAL_UINT16(12, decoded.sequence);

  espnow_proto::buildSetBrightness(msg, 65535, 0, 5, 13);
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kOk);
  TEST_ASSERT_EQUAL_UINT16(65535, espnow_proto::channelIdFromData(decoded));
  TEST_ASSERT_EQUAL_UINT8(0, espnow_proto::brightnessFromData(decoded));
  TEST_ASSERT_EQUAL_UINT8(5, espnow_proto::fadeCodeFromData(decoded));
}

void test_sequence_control_roundtrip() {
  espnow_proto::Message msg{};
  espnow_proto::Message decoded{};
  const uint8_t* raw = reinterpret_cast<const uint8_t*>(&msg);

  espnow_proto::buildSequenceControl(msg, espnow_proto::kSeqOpStart, 0, 20);
  TEST_ASSERT_EQUAL_UINT8(espnow_proto::kTypeSeqControl, msg.type);
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kOk);
  TEST_ASSERT_EQUAL_UINT8(espnow_proto::kSeqOpStart,
                          espnow_proto::seqOpFromData(decoded));

  espnow_proto::buildSequenceControl(msg, espnow_proto::kSeqOpStop, 0, 21);
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kOk);
  TEST_ASSERT_EQUAL_UINT8(espnow_proto::kSeqOpStop,
                          espnow_proto::seqOpFromData(decoded));

  espnow_proto::buildSequenceControl(msg, espnow_proto::kSeqOpJump, 9, 22);
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kOk);
  TEST_ASSERT_EQUAL_UINT8(espnow_proto::kSeqOpJump,
                          espnow_proto::seqOpFromData(decoded));
  TEST_ASSERT_EQUAL_UINT8(9, espnow_proto::seqStepFromData(decoded));
}

void test_announce_roundtrip() {
  espnow_proto::Message msg{};
  espnow_proto::buildAnnounce(msg, 0x0102, 8, 99);

  espnow_proto::Message decoded{};
  TEST_ASSERT_TRUE(espnow_proto::decode(
                       reinterpret_cast<const uint8_t*>(&msg), sizeof(msg),
                       decoded) == espnow_proto::DecodeStatus::kOk);
  TEST_ASSERT_EQUAL_UINT8(espnow_proto::kTypeAnnounce, decoded.type);
  TEST_ASSERT_EQUAL_UINT16(0x0102, espnow_proto::channelIdFromData(decoded));
  TEST_ASSERT_EQUAL_UINT8(8, espnow_proto::countFromData(decoded));
  TEST_ASSERT_EQUAL_UINT16(99, decoded.sequence);
}

void test_heartbeat_roundtrip() {
  espnow_proto::Message msg{};
  espnow_proto::buildHeartbeat(msg, 21, 8, 100);

  espnow_proto::Message decoded{};
  TEST_ASSERT_TRUE(espnow_proto::decode(
                       reinterpret_cast<const uint8_t*>(&msg), sizeof(msg),
                       decoded) == espnow_proto::DecodeStatus::kOk);
  TEST_ASSERT_EQUAL_UINT8(espnow_proto::kTypeHeartbeat, decoded.type);
  TEST_ASSERT_EQUAL_UINT16(21, espnow_proto::channelIdFromData(decoded));
  TEST_ASSERT_EQUAL_UINT8(8, espnow_proto::countFromData(decoded));
}

void test_get_info_roundtrip() {
  espnow_proto::Message msg{};
  espnow_proto::buildGetInfo(msg, 5);

  espnow_proto::Message decoded{};
  TEST_ASSERT_TRUE(espnow_proto::decode(
                       reinterpret_cast<const uint8_t*>(&msg), sizeof(msg),
                       decoded) == espnow_proto::DecodeStatus::kOk);
  TEST_ASSERT_EQUAL_UINT8(espnow_proto::kTypeGetInfo, decoded.type);
  TEST_ASSERT_EQUAL_UINT16(5, decoded.sequence);
}

void test_decode_rejects_bad_size() {
  espnow_proto::Message msg{};
  espnow_proto::buildGetInfo(msg, 1);
  const uint8_t* raw = reinterpret_cast<const uint8_t*>(&msg);
  espnow_proto::Message decoded{};

  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg) - 1, decoded) ==
                   espnow_proto::DecodeStatus::kBadSize);
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg) + 1, decoded) ==
                   espnow_proto::DecodeStatus::kBadSize);
  TEST_ASSERT_TRUE(espnow_proto::decode(nullptr, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kBadSize);
}

void test_decode_rejects_bad_header() {
  espnow_proto::Message decoded{};
  uint8_t raw[sizeof(espnow_proto::Message)];
  espnow_proto::Message msg{};

  msg = {};
  espnow_proto::buildGetInfo(msg, 1);
  msg.magic1 = 0x00;
  espnow_proto::finalize(msg);
  std::memcpy(raw, &msg, sizeof(msg));
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kBadMagic);

  msg = {};
  espnow_proto::buildGetInfo(msg, 1);
  msg.version = 1;  // version antigua
  espnow_proto::finalize(msg);
  std::memcpy(raw, &msg, sizeof(msg));
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kBadVersion);

  msg = {};
  espnow_proto::buildGetInfo(msg, 1);
  msg.type = 0x55;  // tipo desconocido
  espnow_proto::finalize(msg);
  std::memcpy(raw, &msg, sizeof(msg));
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kBadType);
}

void test_decode_rejects_bad_payload() {
  espnow_proto::Message decoded{};
  uint8_t raw[sizeof(espnow_proto::Message)];
  espnow_proto::Message msg{};

  // SET_CHANNEL con channelId 0.
  espnow_proto::buildSetChannel(msg, 0, espnow_proto::kActionOn, 1);
  std::memcpy(raw, &msg, sizeof(msg));
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kBadPayload);

  // SET_CHANNEL con accion invalida.
  espnow_proto::buildSetChannel(msg, 1, espnow_proto::kActionOn, 1);
  msg.data[2] = 3;
  espnow_proto::finalize(msg);
  std::memcpy(raw, &msg, sizeof(msg));
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kBadPayload);

  // ANNOUNCE con firstChannelId 0.
  espnow_proto::buildAnnounce(msg, 0, 8, 1);
  std::memcpy(raw, &msg, sizeof(msg));
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kBadPayload);

  // ANNOUNCE con cuenta 0 o > 8.
  espnow_proto::buildAnnounce(msg, 1, 0, 1);
  std::memcpy(raw, &msg, sizeof(msg));
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kBadPayload);

  espnow_proto::buildAnnounce(msg, 1, 9, 1);
  std::memcpy(raw, &msg, sizeof(msg));
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kBadPayload);

  // ANNOUNCE con firstChannelId demasiado alto (first+7 > 65535).
  espnow_proto::buildAnnounce(msg, ilum::kMaxFirstChannelId + 1, 8, 1);
  std::memcpy(raw, &msg, sizeof(msg));
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kBadPayload);

  // HEARTBEAT con payload invalido (cuenta 0).
  espnow_proto::buildHeartbeat(msg, 1, 0, 1);
  std::memcpy(raw, &msg, sizeof(msg));
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kBadPayload);

  // SET_BRIGHTNESS con brillo > 100 o channelId 0.
  espnow_proto::buildSetBrightness(msg, 1, 101, 0, 1);
  std::memcpy(raw, &msg, sizeof(msg));
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kBadPayload);

  espnow_proto::buildSetBrightness(msg, 0, 50, 0, 1);
  std::memcpy(raw, &msg, sizeof(msg));
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kBadPayload);

  // SEQ_CONTROL con operacion invalida o paso fuera de rango.
  espnow_proto::buildSequenceControl(msg, 3, 0, 1);
  std::memcpy(raw, &msg, sizeof(msg));
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kBadPayload);

  espnow_proto::buildSequenceControl(msg, espnow_proto::kSeqOpJump, 10, 1);
  std::memcpy(raw, &msg, sizeof(msg));
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kBadPayload);
}

void test_decode_rejects_bad_crc() {
  espnow_proto::Message msg{};
  espnow_proto::buildSetChannel(msg, 12, espnow_proto::kActionOn, 3);
  uint8_t raw[sizeof(espnow_proto::Message)];
  std::memcpy(raw, &msg, sizeof(msg));
  raw[6] ^= 0x01;  // alterar payload sin recalcular CRC

  espnow_proto::Message decoded{};
  TEST_ASSERT_TRUE(espnow_proto::decode(raw, sizeof(msg), decoded) ==
                   espnow_proto::DecodeStatus::kBadCrc);
}

void test_authorized_root() {
  ilum::ConfigData cfg = espNowNodeConfig();
  TEST_ASSERT_TRUE(espnow_proto::isAuthorizedRoot(cfg, kRootMac));
  TEST_ASSERT_FALSE(espnow_proto::isAuthorizedRoot(cfg, kOtherMac));
  TEST_ASSERT_FALSE(espnow_proto::isAuthorizedRoot(cfg, nullptr));

  // En modo DCC no hay root autorizado.
  cfg.linkMode = ilum::kLinkModeDcc;
  TEST_ASSERT_FALSE(espnow_proto::isAuthorizedRoot(cfg, kRootMac));
}

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  UNITY_BEGIN();
  RUN_TEST(test_crc16_check_value);
  RUN_TEST(test_set_channel_roundtrip);
  RUN_TEST(test_set_brightness_roundtrip);
  RUN_TEST(test_sequence_control_roundtrip);
  RUN_TEST(test_announce_roundtrip);
  RUN_TEST(test_heartbeat_roundtrip);
  RUN_TEST(test_get_info_roundtrip);
  RUN_TEST(test_decode_rejects_bad_size);
  RUN_TEST(test_decode_rejects_bad_header);
  RUN_TEST(test_decode_rejects_bad_payload);
  RUN_TEST(test_decode_rejects_bad_crc);
  RUN_TEST(test_authorized_root);
  return UNITY_END();
}
