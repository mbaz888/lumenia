// Pruebas unitarias en host (PlatformIO native + Unity) para LightingManager.
// Ejecutar: pio test -e native

#include <unity.h>

#include "lighting_manager.h"

namespace {

ilum::ConfigData defaultConfig() {
  ilum::ConfigData cfg;
  ilum::makeDefaults(cfg);
  // Las pruebas clasicas esperan cambios instantaneos: fader 0 por defecto.
  for (uint8_t i = 0; i < ilum::kChannelCount; ++i) {
    cfg.channels[i].fadeMs = 0;
  }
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
  lm.applyConfig(cfg, 0);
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


void test_brightness_percent_and_on_off() {
  ilum::ConfigData cfg = defaultConfig();
  lighting::LightingManager lm;
  lm.begin(cfg, 0);

  // Brillo > 0 enciende el canal aunque estuviera apagado.
  lm.setBrightness(1, 40, lighting::Source::kEspNow, 100);
  TEST_ASSERT_EQUAL_UINT8(0x02, lm.tick(100));
  TEST_ASSERT_EQUAL_UINT8(40, lm.outputBrightness(1));
  TEST_ASSERT_TRUE(lm.command(1) == lighting::Command::kOn);
  TEST_ASSERT_TRUE(lm.source(1) == lighting::Source::kEspNow);

  // OFF y ON conservan el ultimo nivel de brillo.
  lm.setCommand(1, lighting::Command::kOff, lighting::Source::kWeb, 200);
  TEST_ASSERT_EQUAL_UINT8(0x00, lm.tick(200));
  lm.setCommand(1, lighting::Command::kOn, lighting::Source::kWeb, 300);
  TEST_ASSERT_EQUAL_UINT8(0x02, lm.tick(300));
  TEST_ASSERT_EQUAL_UINT8(40, lm.outputBrightness(1));

  // Brillo 0 apaga el canal sin perder el nivel.
  lm.setBrightness(1, 0, lighting::Source::kWeb, 400);
  TEST_ASSERT_EQUAL_UINT8(0x00, lm.tick(400));
  lm.setCommand(1, lighting::Command::kOn, lighting::Source::kWeb, 500);
  TEST_ASSERT_EQUAL_UINT8(0x02, lm.tick(500));
  TEST_ASSERT_EQUAL_UINT8(40, lm.outputBrightness(1));

  // Valores > 100 se saturan a 100 %.
  lm.setBrightness(1, 150, lighting::Source::kWeb, 600);
  TEST_ASSERT_EQUAL_UINT8(0x02, lm.tick(600));
  TEST_ASSERT_EQUAL_UINT8(100, lm.outputBrightness(1));

  // Brillo con parpadeo: la fase ON usa el nivel de brillo.
  lm.setBrightness(2, 50, lighting::Source::kWeb, 700);
  lm.setCommand(2, lighting::Command::kBlink, lighting::Source::kWeb, 700);
  lm.tick(700);
  TEST_ASSERT_EQUAL_UINT8(50, lm.outputBrightness(2));
  lm.tick(1200);  // fase OFF del parpadeo (periodo 1000 ms)
  TEST_ASSERT_EQUAL_UINT8(0, lm.outputBrightness(2));
}

void test_fade_on_off_and_brightness_override() {
  ilum::ConfigData cfg = defaultConfig();
  cfg.channels[0].fadeMs = 1000;
  lighting::LightingManager lm;
  lm.begin(cfg, 0);

  // ON con fader de 1 s.
  lm.setCommand(0, lighting::Command::kOn, lighting::Source::kDcc, 1000);
  lm.tick(1000);
  TEST_ASSERT_EQUAL_UINT8(0, lm.outputBrightness(0));
  lm.tick(1500);
  TEST_ASSERT_EQUAL_UINT8(50, lm.outputBrightness(0));
  lm.tick(2000);
  TEST_ASSERT_EQUAL_UINT8(100, lm.outputBrightness(0));

  // OFF con fader de 1 s.
  lm.setCommand(0, lighting::Command::kOff, lighting::Source::kDcc, 2000);
  lm.tick(2000);
  TEST_ASSERT_EQUAL_UINT8(100, lm.outputBrightness(0));
  lm.tick(2500);
  TEST_ASSERT_EQUAL_UINT8(50, lm.outputBrightness(0));
  lm.tick(3000);
  TEST_ASSERT_EQUAL_UINT8(0, lm.outputBrightness(0));

  // Cambio de brillo con override de 500 ms.
  lm.setBrightness(0, 100, lighting::Source::kEspNow, 4000, 0);
  lm.tick(4000);
  TEST_ASSERT_EQUAL_UINT8(100, lm.outputBrightness(0));
  lm.setBrightness(0, 20, lighting::Source::kEspNow, 4000, 500);
  lm.tick(4250);
  TEST_ASSERT_EQUAL_UINT8(60, lm.outputBrightness(0));
  lm.tick(4500);
  TEST_ASSERT_EQUAL_UINT8(20, lm.outputBrightness(0));

  // Override instantaneo (0 ms).
  lm.setBrightness(0, 80, lighting::Source::kEspNow, 5000, 0);
  lm.tick(5000);
  TEST_ASSERT_EQUAL_UINT8(80, lm.outputBrightness(0));
}

void test_sequence_cycle_and_flash_patterns() {
  ilum::ConfigData cfg = defaultConfig();
  cfg.sequenceStepCount = 2;
  // Paso 0: canal 1 ON, canal 2 OFF, canal 3 flash TV.
  cfg.sequenceSteps[0].actions[0] = ilum::kSeqActionOn;
  cfg.sequenceSteps[0].actions[1] = ilum::kSeqActionOff;
  cfg.sequenceSteps[0].actions[2] = ilum::kSeqActionFlashTv;
  // Paso 1: canal 1 OFF, canal 2 ON, canal 3 flash fluorescente.
  cfg.sequenceSteps[1].actions[0] = ilum::kSeqActionOff;
  cfg.sequenceSteps[1].actions[1] = ilum::kSeqActionOn;
  cfg.sequenceSteps[1].actions[2] = ilum::kSeqActionFlashTube;

  lighting::LightingManager lm;
  lm.begin(cfg, 0);
  TEST_ASSERT_FALSE(lm.sequenceRunning());
  TEST_ASSERT_TRUE(lm.startSequence(0));
  TEST_ASSERT_TRUE(lm.sequenceRunning());
  TEST_ASSERT_EQUAL_UINT8(0, lm.sequenceStep());
  TEST_ASSERT_EQUAL_UINT8(2, lm.sequenceStepCount());

  uint8_t mask = lm.tick(0);
  TEST_ASSERT_EQUAL_UINT8(0, lm.sequenceStep());
  TEST_ASSERT_TRUE((mask & 0x01) != 0);  // canal 1 ON
  TEST_ASSERT_FALSE((mask & 0x02) != 0); // canal 2 OFF
  TEST_ASSERT_TRUE((mask & 0x04) != 0);  // canal 3 flash TV
  TEST_ASSERT_EQUAL_UINT8(100, lm.outputBrightness(0));

  // La luz de TV varía de brillo con el tiempo.
  const uint8_t tvFirst = lm.outputBrightness(2);
  bool tvVaried = false;
  for (uint32_t t = 50; t <= 5000; t += 50) {
    lm.tick(t);
    const uint8_t b = lm.outputBrightness(2);
    if (b != tvFirst) tvVaried = true;
    TEST_ASSERT_TRUE(b >= 30 && b <= 100);
  }
  TEST_ASSERT_TRUE(tvVaried);

  // A los 30 s se pasa al paso 1.
  mask = lm.tick(30000);
  TEST_ASSERT_EQUAL_UINT8(1, lm.sequenceStep());
  TEST_ASSERT_FALSE((mask & 0x01) != 0);
  TEST_ASSERT_TRUE((mask & 0x02) != 0);
  TEST_ASSERT_EQUAL_UINT8(100, lm.outputBrightness(1));

  // El flash de fluorescente averiada alterna entre encendido y apagado.
  bool tubeSawOn = false;
  bool tubeSawOff = false;
  for (uint32_t t = 30000; t <= 45000; t += 20) {
    lm.tick(t);
    const uint8_t b = lm.outputBrightness(2);
    if (b == 0) tubeSawOff = true;
    if (b == 100) tubeSawOn = true;
  }
  TEST_ASSERT_TRUE(tubeSawOn);
  TEST_ASSERT_TRUE(tubeSawOff);
  TEST_ASSERT_EQUAL_UINT8(1, lm.sequenceStep());

  // Secuencia ciclica: a los 60 s vuelve al paso 0.
  mask = lm.tick(60000);
  TEST_ASSERT_EQUAL_UINT8(0, lm.sequenceStep());
  TEST_ASSERT_TRUE((mask & 0x01) != 0);
  TEST_ASSERT_FALSE((mask & 0x02) != 0);
}

void test_sequence_jump_stop_and_empty() {
  ilum::ConfigData cfg = defaultConfig();
  cfg.sequenceStepCount = 3;
  cfg.sequenceSteps[0].actions[0] = ilum::kSeqActionOn;
  cfg.sequenceSteps[1].actions[7] = ilum::kSeqActionOn;
  // Paso 2: todo OFF.
  lighting::LightingManager lm;
  lm.begin(cfg, 0);

  TEST_ASSERT_FALSE(lm.jumpSequenceStep(3, 0));
  TEST_ASSERT_FALSE(lm.sequenceRunning());

  TEST_ASSERT_TRUE(lm.jumpSequenceStep(1, 100));
  TEST_ASSERT_TRUE(lm.sequenceRunning());
  TEST_ASSERT_EQUAL_UINT8(1, lm.sequenceStep());
  TEST_ASSERT_EQUAL_UINT8(0x80, lm.tick(100));

  // Saltar al paso 2 (apagado) mantiene la secuencia en curso.
  TEST_ASSERT_TRUE(lm.jumpSequenceStep(2, 200));
  TEST_ASSERT_EQUAL_UINT8(0x00, lm.tick(200));
  TEST_ASSERT_TRUE(lm.sequenceRunning());

  // Detener apaga todos los canales.
  TEST_ASSERT_TRUE(lm.jumpSequenceStep(0, 300));
  TEST_ASSERT_EQUAL_UINT8(0x01, lm.tick(300));
  lm.stopSequence(400);
  TEST_ASSERT_FALSE(lm.sequenceRunning());
  TEST_ASSERT_EQUAL_UINT8(0x00, lm.tick(400));

  // Secuencia vacia: no se puede iniciar.
  ilum::ConfigData empty = defaultConfig();
  lighting::LightingManager lm2;
  lm2.begin(empty, 0);
  TEST_ASSERT_FALSE(lm2.startSequence(0));
  TEST_ASSERT_FALSE(lm2.sequenceRunning());
  TEST_ASSERT_FALSE(lm2.jumpSequenceStep(0, 0));
}

void test_manual_command_cancels_sequence() {
  ilum::ConfigData cfg = defaultConfig();
  cfg.sequenceStepCount = 2;
  cfg.sequenceSteps[0].actions[0] = ilum::kSeqActionOn;
  cfg.sequenceSteps[0].actions[1] = ilum::kSeqActionFlashTv;
  cfg.sequenceSteps[1].actions[0] = ilum::kSeqActionOff;
  cfg.sequenceSteps[1].actions[1] = ilum::kSeqActionOn;

  lighting::LightingManager lm;
  lm.begin(cfg, 0);
  TEST_ASSERT_TRUE(lm.startSequence(0));
  lm.tick(0);
  TEST_ASSERT_TRUE(lm.outputOn(0));
  TEST_ASSERT_TRUE(lm.outputOn(1));

  // Un comando manual sobre un canal cancela la secuencia: el canal en flash
  // se apaga y el demas conserva su estado.
  lm.setCommand(1, lighting::Command::kOff, lighting::Source::kWeb, 100);
  TEST_ASSERT_FALSE(lm.sequenceRunning());
  lm.tick(100);
  TEST_ASSERT_TRUE(lm.outputOn(0));
  TEST_ASSERT_FALSE(lm.outputOn(1));
  TEST_ASSERT_TRUE(lm.source(1) == lighting::Source::kWeb);

  // Tras cancelar, un ON manual en un canal en flash funciona normal.
  lm.setCommand(1, lighting::Command::kOn, lighting::Source::kWeb, 200);
  lm.tick(200);
  TEST_ASSERT_TRUE(lm.outputOn(1));
  TEST_ASSERT_TRUE(lm.command(1) == lighting::Command::kOn);
  TEST_ASSERT_TRUE(lm.source(1) == lighting::Source::kWeb);

  // applyConfig detiene una secuencia en curso.
  TEST_ASSERT_TRUE(lm.startSequence(300));
  lm.tick(300);
  TEST_ASSERT_TRUE(lm.sequenceRunning());
  lm.applyConfig(cfg, 400);
  TEST_ASSERT_FALSE(lm.sequenceRunning());
  TEST_ASSERT_EQUAL_UINT8(0x00, lm.tick(400));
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
  RUN_TEST(test_brightness_percent_and_on_off);
  RUN_TEST(test_fade_on_off_and_brightness_override);
  RUN_TEST(test_sequence_cycle_and_flash_patterns);
  RUN_TEST(test_sequence_jump_stop_and_empty);
  RUN_TEST(test_manual_command_cancels_sequence);
  RUN_TEST(test_names);
  return UNITY_END();
}
