// Pruebas unitarias en host (PlatformIO native + Unity) para LightingManager.
// Ejecutar: pio test -e native

#include <unity.h>

#include "lighting_manager.h"

namespace {

ilum::ConfigData defaultConfig() {
  ilum::ConfigData cfg;
  ilum::makeDefaults(cfg);
  return cfg;
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_begin_turns_all_off() {
  ilum::ConfigData cfg = defaultConfig();
  lighting::LightingManager lm;
  lm.begin(cfg, 0);

  TEST_ASSERT_EQUAL_UINT8(0, lm.outputMask());
  for (uint8_t ch = 0; ch < ilum::kChannelCount; ++ch) {
    TEST_ASSERT_TRUE(lm.command(ch) == lighting::Command::kOff);
    TEST_ASSERT_TRUE(lm.source(ch) == lighting::Source::kNone);
    TEST_ASSERT_FALSE(lm.outputOn(ch));
  }
}

void test_on_and_off_single_channel() {
  ilum::ConfigData cfg = defaultConfig();
  lighting::LightingManager lm;
  lm.begin(cfg, 0);

  lm.setCommand(5, lighting::Command::kOn, lighting::Source::kDcc, 100);
  TEST_ASSERT_EQUAL_UINT8(1u << 5, lm.tick(100));
  TEST_ASSERT_TRUE(lm.outputOn(5));
  TEST_ASSERT_TRUE(lm.command(5) == lighting::Command::kOn);
  TEST_ASSERT_TRUE(lm.source(5) == lighting::Source::kDcc);
  TEST_ASSERT_FALSE(lm.outputOn(4));

  lm.setCommand(5, lighting::Command::kOff, lighting::Source::kEspNow, 200);
  TEST_ASSERT_EQUAL_UINT8(0, lm.tick(200));
  TEST_ASSERT_TRUE(lm.source(5) == lighting::Source::kEspNow);
}

void test_eight_channels_independent() {
  ilum::ConfigData cfg = defaultConfig();
  lighting::LightingManager lm;
  lm.begin(cfg, 0);

  for (uint8_t ch = 0; ch < ilum::kChannelCount; ++ch) {
    lm.setCommand(ch, lighting::Command::kOn, lighting::Source::kWeb, 10);
    const uint8_t mask = lm.tick(10);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>((1u << (ch + 1)) - 1), mask);
    TEST_ASSERT_TRUE(lm.outputOn(ch));
  }
  for (uint8_t ch = 0; ch < ilum::kChannelCount; ++ch) {
    lm.setCommand(ch, lighting::Command::kOff, lighting::Source::kWeb, 20);
  }
  TEST_ASSERT_EQUAL_UINT8(0, lm.tick(20));
}

void test_invalid_channel_ignored() {
  ilum::ConfigData cfg = defaultConfig();
  lighting::LightingManager lm;
  lm.begin(cfg, 0);

  lm.setCommand(ilum::kChannelCount, lighting::Command::kOn,
                lighting::Source::kDcc, 0);
  TEST_ASSERT_EQUAL_UINT8(0, lm.tick(0));
  TEST_ASSERT_TRUE(lm.command(ilum::kChannelCount) == lighting::Command::kOff);
  TEST_ASSERT_FALSE(lm.outputOn(ilum::kChannelCount));
}

void test_steady_on_stays_on() {
  ilum::ConfigData cfg = defaultConfig();
  lighting::LightingManager lm;
  lm.begin(cfg, 0);

  lm.setCommand(0, lighting::Command::kOn, lighting::Source::kDcc, 1000);
  const uint32_t times[] = {1000, 1500, 10000, 999999};
  for (uint32_t t : times) {
    TEST_ASSERT_EQUAL_UINT8(0x01, lm.tick(t));
  }
}

void test_explicit_blink_timing() {
  ilum::ConfigData cfg = defaultConfig();  // blinkPeriodMs = 1000
  lighting::LightingManager lm;
  lm.begin(cfg, 0);

  lm.setCommand(1, lighting::Command::kBlink, lighting::Source::kWeb, 1000);
  // Fase encendida [0, 500), apagada [500, 1000).
  TEST_ASSERT_EQUAL_UINT8(0x02, lm.tick(1000));
  TEST_ASSERT_EQUAL_UINT8(0x02, lm.tick(1499));
  TEST_ASSERT_EQUAL_UINT8(0x00, lm.tick(1500));
  TEST_ASSERT_EQUAL_UINT8(0x00, lm.tick(1999));
  TEST_ASSERT_EQUAL_UINT8(0x02, lm.tick(2000));
  TEST_ASSERT_EQUAL_UINT8(0x02, lm.tick(2500 - 1));
  TEST_ASSERT_EQUAL_UINT8(0x00, lm.tick(2500));
}

void test_on_follows_configured_blink_behavior() {
  ilum::ConfigData cfg = defaultConfig();
  cfg.channels[2].behavior = ilum::kBehaviorBlink;
  cfg.channels[2].blinkPeriodMs = 400;  // on [0,200), off [200,400)
  lighting::LightingManager lm;
  lm.begin(cfg, 0);

  lm.setCommand(2, lighting::Command::kOn, lighting::Source::kDcc, 100);
  TEST_ASSERT_EQUAL_UINT8(0x04, lm.tick(100));
  TEST_ASSERT_EQUAL_UINT8(0x04, lm.tick(299));
  TEST_ASSERT_EQUAL_UINT8(0x00, lm.tick(300));
  TEST_ASSERT_EQUAL_UINT8(0x04, lm.tick(500));
}

void test_simultaneous_blink_different_periods() {
  ilum::ConfigData cfg = defaultConfig();
  cfg.channels[0].blinkPeriodMs = 1000;  // on [0,500)
  cfg.channels[1].blinkPeriodMs = 500;   // on [0,250)
  lighting::LightingManager lm;
  lm.begin(cfg, 0);

  lm.setCommand(0, lighting::Command::kBlink, lighting::Source::kDcc, 0);
  lm.setCommand(1, lighting::Command::kBlink, lighting::Source::kEspNow, 0);
  lm.setCommand(2, lighting::Command::kOn, lighting::Source::kWeb, 0);

  TEST_ASSERT_EQUAL_UINT8(0x07, lm.tick(0));    // ambos parpadeos ON + fijo
  TEST_ASSERT_EQUAL_UINT8(0x05, lm.tick(250));  // ch1 OFF, ch0 ON, ch2 fijo ON
  TEST_ASSERT_EQUAL_UINT8(0x05, lm.tick(499));
  TEST_ASSERT_EQUAL_UINT8(0x06, lm.tick(500));  // ch0 OFF, ch1 nuevo ciclo ON, ch2 fijo
  TEST_ASSERT_EQUAL_UINT8(0x04, lm.tick(750));  // ch1 OFF, ch2 fijo
  TEST_ASSERT_EQUAL_UINT8(0x07, lm.tick(1000)); // nuevo ciclo
}

void test_command_change_rephases_blink() {
  ilum::ConfigData cfg = defaultConfig();
  lighting::LightingManager lm;
  lm.begin(cfg, 0);

  lm.setCommand(3, lighting::Command::kBlink, lighting::Source::kDcc, 1000);
  TEST_ASSERT_EQUAL_UINT8(0x08, lm.tick(1000));
  // Recibir el mismo comando de nuevo no reinicia la fase.
  lm.setCommand(3, lighting::Command::kBlink, lighting::Source::kDcc, 1400);
  TEST_ASSERT_EQUAL_UINT8(0x08, lm.tick(1499));
  TEST_ASSERT_EQUAL_UINT8(0x00, lm.tick(1500));
  // Cambiar de comando si reinicia la fase (empieza encendido).
  lm.setCommand(3, lighting::Command::kOff, lighting::Source::kDcc, 1600);
  lm.setCommand(3, lighting::Command::kBlink, lighting::Source::kDcc, 1700);
  TEST_ASSERT_EQUAL_UINT8(0x08, lm.tick(1700));
  TEST_ASSERT_EQUAL_UINT8(0x08, lm.tick(2199));
  TEST_ASSERT_EQUAL_UINT8(0x00, lm.tick(2200));
}

void test_apply_config_updates_behavior_without_resetting_command() {
  ilum::ConfigData cfg = defaultConfig();
  lighting::LightingManager lm;
  lm.begin(cfg, 0);

  lm.setCommand(4, lighting::Command::kOn, lighting::Source::kDcc, 0);
  TEST_ASSERT_EQUAL_UINT8(0x10, lm.tick(0));

  cfg.channels[4].behavior = ilum::kBehaviorBlink;
  cfg.channels[4].blinkPeriodMs = 1000;
  lm.applyConfig(cfg);
  TEST_ASSERT_TRUE(lm.command(4) == lighting::Command::kOn);
  TEST_ASSERT_EQUAL_UINT8(0x10, lm.tick(0));
  TEST_ASSERT_EQUAL_UINT8(0x00, lm.tick(500));
  TEST_ASSERT_EQUAL_UINT8(0x10, lm.tick(1000));
}

void test_millis_wraparound() {
  ilum::ConfigData cfg = defaultConfig();  // periodo 1000
  lighting::LightingManager lm;
  lm.begin(cfg, 0);

  const uint32_t start = 0xFFFFFF00u;  // -256 ms
  lm.setCommand(0, lighting::Command::kBlink, lighting::Source::kDcc, start);
  TEST_ASSERT_EQUAL_UINT8(0x01, lm.tick(start));
  TEST_ASSERT_EQUAL_UINT8(0x01, lm.tick(start + 100));
  // start + 500 = 0x000000F4 (cruza el desbordamiento de millis)
  TEST_ASSERT_EQUAL_UINT8(0x00, lm.tick(start + 500));
  TEST_ASSERT_EQUAL_UINT8(0x00, lm.tick(start + 999));
  TEST_ASSERT_EQUAL_UINT8(0x01, lm.tick(start + 1000));
}

void test_names() {
  TEST_ASSERT_EQUAL_STRING("OFF", lighting::commandName(lighting::Command::kOff));
  TEST_ASSERT_EQUAL_STRING("ON", lighting::commandName(lighting::Command::kOn));
  TEST_ASSERT_EQUAL_STRING("BLINK",
                           lighting::commandName(lighting::Command::kBlink));
  TEST_ASSERT_EQUAL_STRING("DCC", lighting::sourceName(lighting::Source::kDcc));
  TEST_ASSERT_EQUAL_STRING("ESPNOW",
                           lighting::sourceName(lighting::Source::kEspNow));
  TEST_ASSERT_EQUAL_STRING("WEB", lighting::sourceName(lighting::Source::kWeb));
}

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  UNITY_BEGIN();
  RUN_TEST(test_begin_turns_all_off);
  RUN_TEST(test_on_and_off_single_channel);
  RUN_TEST(test_eight_channels_independent);
  RUN_TEST(test_invalid_channel_ignored);
  RUN_TEST(test_steady_on_stays_on);
  RUN_TEST(test_explicit_blink_timing);
  RUN_TEST(test_on_follows_configured_blink_behavior);
  RUN_TEST(test_simultaneous_blink_different_periods);
  RUN_TEST(test_command_change_rephases_blink);
  RUN_TEST(test_apply_config_updates_behavior_without_resetting_command);
  RUN_TEST(test_millis_wraparound);
  RUN_TEST(test_names);
  return UNITY_END();
}
