// Pruebas unitarias en host (PlatformIO native + Unity) para ilum_config.
// Ejecutar: pio test -e native

#include <unity.h>

#include <cstring>

#include "ilum_config.h"

namespace {

constexpr uint8_t kValidRootMac[6] = {0x24, 0x0A, 0xC4, 0x11, 0x22, 0x33};

ilum::ConfigData validConfig() {
  ilum::ConfigData cfg;
  ilum::makeDefaults(cfg);
  return cfg;
}

ilum::ConfigData espNowConfig() {
  ilum::ConfigData cfg;
  ilum::makeDefaults(cfg);
  cfg.linkMode = ilum::kLinkModeEspNow;
  std::memcpy(cfg.rootMac, kValidRootMac, 6);
  cfg.firstChannelId = 11;
  return cfg;
}

ilum::ValidationError validateWithFreshCrc(ilum::ConfigData& cfg) {
  ilum::updateCrc(cfg);
  ilum::ValidationError err = ilum::ValidationError::kNone;
  ilum::validate(cfg, &err);
  return err;
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_defaults_are_valid() {
  ilum::ConfigData cfg;
  ilum::makeDefaults(cfg);

  ilum::ValidationError err = ilum::ValidationError::kChannelField;
  TEST_ASSERT_TRUE(ilum::validate(cfg, &err));
  TEST_ASSERT_TRUE(err == ilum::ValidationError::kNone);

  TEST_ASSERT_EQUAL_UINT32(ilum::kConfigMagic, cfg.magic);
  TEST_ASSERT_EQUAL_UINT16(ilum::kConfigVersion, cfg.version);
  TEST_ASSERT_EQUAL_UINT16(sizeof(ilum::ConfigData), cfg.size);
  TEST_ASSERT_EQUAL_UINT8(ilum::kLinkModeDcc, cfg.linkMode);
  TEST_ASSERT_EQUAL_UINT8(ilum::kLedModeDirect, cfg.ledMode);
  TEST_ASSERT_EQUAL_UINT16(ilum::kDefaultDccBaseAddress, cfg.dccBaseAddress);
  TEST_ASSERT_EQUAL_UINT16(ilum::kDefaultFirstChannelId, cfg.firstChannelId);

  for (uint8_t i = 0; i < 6; ++i) {
    TEST_ASSERT_EQUAL_UINT8(0, cfg.rootMac[i]);
  }
  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
    TEST_ASSERT_EQUAL_UINT16(ilum::kDefaultBlinkPeriodMs,
                             cfg.channels[i].blinkPeriodMs);
    TEST_ASSERT_EQUAL_UINT16(ilum::kDefaultFadeMs, cfg.channels[i].fadeMs);
    TEST_ASSERT_EQUAL_UINT8(ilum::kBehaviorSteady, cfg.channels[i].behavior);
  }
  TEST_ASSERT_EQUAL_UINT8(0, cfg.sequenceStepCount);
  for (uint8_t step = 0; step < ilum::kMaxSequenceSteps; ++step) {
    for (uint8_t ch = 0; ch < ilum::kChannelCount; ++ch) {
      TEST_ASSERT_EQUAL_UINT8(ilum::kSeqActionOff,
                              cfg.sequenceSteps[step].actions[ch]);
    }
  }
}

void test_crc_detects_corruption() {
  ilum::ConfigData cfg = validConfig();
  cfg.dccBaseAddress = 42u;  // sin recalcular CRC

  ilum::ValidationError err = ilum::ValidationError::kNone;
  TEST_ASSERT_FALSE(ilum::validate(cfg, &err));
  TEST_ASSERT_TRUE(err == ilum::ValidationError::kCrc);
}

void test_crc_matches_standard_check_value() {
  // Valor de control conocido de CRC-32: "123456789" -> 0xCBF43926.
  const char* data = "123456789";
  TEST_ASSERT_EQUAL_UINT32(0xCBF43926u, ilum::crc32(data, std::strlen(data)));
}

void test_header_errors() {
  ilum::ValidationError err = ilum::ValidationError::kNone;

  ilum::ConfigData cfg = validConfig();
  cfg.magic = 0x12345678u;
  TEST_ASSERT_FALSE(ilum::validate(cfg, &err));
  TEST_ASSERT_TRUE(err == ilum::ValidationError::kMagic);

  cfg = validConfig();
  cfg.version = 1;  // version antigua no soportada
  TEST_ASSERT_FALSE(ilum::validate(cfg, &err));
  TEST_ASSERT_TRUE(err == ilum::ValidationError::kVersion);

  cfg = validConfig();
  cfg.size = static_cast<uint16_t>(sizeof(ilum::ConfigData) - 4);
  TEST_ASSERT_FALSE(ilum::validate(cfg, &err));
  TEST_ASSERT_TRUE(err == ilum::ValidationError::kSize);
}

void test_link_mode_validated() {
  ilum::ConfigData cfg = validConfig();
  cfg.linkMode = 2;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kLinkMode);
}

void test_led_mode_validated() {
  ilum::ConfigData cfg = validConfig();
  cfg.ledMode = ilum::kLedModeWs2812;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kNone);

  cfg = validConfig();
  cfg.ledMode = 2;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kLedMode);

  // Ambos modos de enlace aceptan cualquier modo de LEDs.
  cfg = espNowConfig();
  cfg.ledMode = ilum::kLedModeWs2812;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kNone);
}

void test_channel_fields() {
  ilum::ConfigData cfg = validConfig();
  cfg.channels[0].blinkPeriodMs = ilum::kMinBlinkPeriodMs - 1;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) ==
                   ilum::ValidationError::kChannelField);

  cfg = validConfig();
  cfg.channels[0].blinkPeriodMs = ilum::kMaxBlinkPeriodMs + 1;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) ==
                   ilum::ValidationError::kChannelField);

  cfg = validConfig();
  cfg.channels[0].behavior = 2;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) ==
                   ilum::ValidationError::kChannelField);

  cfg = validConfig();
  cfg.channels[0].behavior = ilum::kBehaviorBlink;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kNone);

  // Fader: 0 (instantaneo) y maximo son validos; por encima no.
  cfg = validConfig();
  cfg.channels[7].fadeMs = ilum::kMinFadeMs;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kNone);

  cfg = validConfig();
  cfg.channels[7].fadeMs = ilum::kMaxFadeMs;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kNone);

  cfg = validConfig();
  cfg.channels[0].fadeMs = ilum::kMaxFadeMs + 1;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) ==
                   ilum::ValidationError::kChannelField);
}

void test_sequence_fields() {
  // Secuencia valida de 2 pasos con las cuatro acciones.
  ilum::ConfigData cfg = validConfig();
  cfg.sequenceStepCount = 2;
  cfg.sequenceSteps[0].actions[0] = ilum::kSeqActionOn;
  cfg.sequenceSteps[0].actions[1] = ilum::kSeqActionFlashTv;
  cfg.sequenceSteps[1].actions[2] = ilum::kSeqActionFlashTube;
  cfg.sequenceSteps[1].actions[3] = ilum::kSeqActionOff;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kNone);

  // Numero de pasos fuera de rango.
  cfg = validConfig();
  cfg.sequenceStepCount = ilum::kMaxSequenceSteps + 1;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) ==
                   ilum::ValidationError::kSequenceField);

  // Maximo de pasos permitido.
  cfg = validConfig();
  cfg.sequenceStepCount = ilum::kMaxSequenceSteps;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kNone);

  // Accion desconocida en un paso activo.
  cfg = validConfig();
  cfg.sequenceStepCount = 1;
  cfg.sequenceSteps[0].actions[5] = 4;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) ==
                   ilum::ValidationError::kSequenceField);

  // Los pasos inactivos no se validan.
  cfg = validConfig();
  cfg.sequenceStepCount = 1;
  cfg.sequenceSteps[0].actions[0] = ilum::kSeqActionOn;
  cfg.sequenceSteps[1].actions[0] = 9;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kNone);
}

void test_dcc_mode_base_address() {
  ilum::ConfigData cfg = validConfig();
  cfg.dccBaseAddress = ilum::kMinDccBaseAddress;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kNone);

  cfg = validConfig();
  cfg.dccBaseAddress = ilum::kMaxDccBaseAddress;  // 2037 -> 2037..2044
  TEST_ASSERT_EQUAL_UINT16(2037, ilum::kMaxDccBaseAddress);
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kNone);

  cfg = validConfig();
  cfg.dccBaseAddress = 0;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kDccBase);

  cfg = validConfig();
  cfg.dccBaseAddress = ilum::kMaxDccBaseAddress + 1;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kDccBase);

  // En modo DCC no se validan los campos exclusivos de ESP-NOW.
  cfg = validConfig();
  cfg.rootMac[0] = 0x01;  // multicast, pero irrelevante en modo DCC
  cfg.firstChannelId = 0;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kNone);
}

void test_espnow_mode_root_mac_and_first_channel() {
  ilum::ConfigData cfg = espNowConfig();
  TEST_ASSERT_EQUAL_UINT8(11, cfg.firstChannelId);
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kNone);

  // MAC sin configurar (todo ceros).
  cfg = espNowConfig();
  std::memset(cfg.rootMac, 0, 6);
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kRootMac);

  // MAC broadcast.
  cfg = espNowConfig();
  std::memset(cfg.rootMac, 0xFF, 6);
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kRootMac);

  // MAC multicast.
  cfg = espNowConfig();
  cfg.rootMac[0] = 0x01;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kRootMac);

  // firstChannelId fuera de rango.
  cfg = espNowConfig();
  cfg.firstChannelId = 0;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) ==
                   ilum::ValidationError::kFirstChannel);

  cfg = espNowConfig();
  cfg.firstChannelId = ilum::kMaxFirstChannelId + 1;
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) ==
                   ilum::ValidationError::kFirstChannel);

  cfg = espNowConfig();
  cfg.firstChannelId = ilum::kMaxFirstChannelId;  // 65528 -> 65528..65535
  TEST_ASSERT_EQUAL_UINT16(65528, ilum::kMaxFirstChannelId);
  TEST_ASSERT_TRUE(validateWithFreshCrc(cfg) == ilum::ValidationError::kNone);
}

void test_mac_unicast_helper() {
  TEST_ASSERT_TRUE(ilum::macIsValidUnicast(kValidRootMac));
  const uint8_t broadcastMac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  TEST_ASSERT_FALSE(ilum::macIsValidUnicast(broadcastMac));
  const uint8_t zeroMac[6] = {0, 0, 0, 0, 0, 0};
  TEST_ASSERT_FALSE(ilum::macIsValidUnicast(zeroMac));
  const uint8_t multicastMac[6] = {0x01, 0x00, 0x5E, 0x00, 0x00, 0x01};
  TEST_ASSERT_FALSE(ilum::macIsValidUnicast(multicastMac));
}

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  UNITY_BEGIN();
  RUN_TEST(test_defaults_are_valid);
  RUN_TEST(test_crc_detects_corruption);
  RUN_TEST(test_crc_matches_standard_check_value);
  RUN_TEST(test_header_errors);
  RUN_TEST(test_link_mode_validated);
  RUN_TEST(test_led_mode_validated);
  RUN_TEST(test_channel_fields);
  RUN_TEST(test_sequence_fields);
  RUN_TEST(test_dcc_mode_base_address);
  RUN_TEST(test_espnow_mode_root_mac_and_first_channel);
  RUN_TEST(test_mac_unicast_helper);
  return UNITY_END();
}
