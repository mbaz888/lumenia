// Pruebas unitarias en host (PlatformIO native + Unity) para ilum_commands.
// Ejecutar: pio test -e native

#include <unity.h>

#include <cstring>
#include <deque>

#include "command_queue.h"

namespace {

ilum::ConfigData dccConfig(uint16_t base) {
  ilum::ConfigData cfg;
  ilum::makeDefaults(cfg);
  cfg.linkMode = ilum::kLinkModeDcc;
  cfg.dccBaseAddress = base;
  return cfg;
}

ilum::ConfigData espNowConfig(uint16_t firstChannelId) {
  ilum::ConfigData cfg;
  ilum::makeDefaults(cfg);
  cfg.linkMode = ilum::kLinkModeEspNow;
  const uint8_t mac[6] = {0x24, 0x0A, 0xC4, 0x11, 0x22, 0x33};
  std::memcpy(cfg.rootMac, mac, 6);
  cfg.firstChannelId = firstChannelId;
  return cfg;
}

commands::Command makeCommand(uint8_t channel, lighting::Command action,
                              lighting::Source source) {
  commands::Command cmd{};
  cmd.channel = channel;
  cmd.action = action;
  cmd.source = source;
  return cmd;
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_queue_fifo_order() {
  commands::CommandQueue q;
  TEST_ASSERT_TRUE(q.empty());
  TEST_ASSERT_TRUE(q.push(makeCommand(0, lighting::Command::kOn,
                                      lighting::Source::kDcc)));
  TEST_ASSERT_TRUE(q.push(makeCommand(3, lighting::Command::kOff,
                                      lighting::Source::kEspNow)));
  TEST_ASSERT_TRUE(q.push(makeCommand(7, lighting::Command::kBlink,
                                      lighting::Source::kWeb)));
  TEST_ASSERT_FALSE(q.empty());

  commands::Command out{};
  TEST_ASSERT_TRUE(q.pop(out));
  TEST_ASSERT_EQUAL_UINT8(0, out.channel);
  TEST_ASSERT_TRUE(out.action == lighting::Command::kOn);
  TEST_ASSERT_TRUE(out.source == lighting::Source::kDcc);

  TEST_ASSERT_TRUE(q.pop(out));
  TEST_ASSERT_EQUAL_UINT8(3, out.channel);
  TEST_ASSERT_TRUE(out.action == lighting::Command::kOff);
  TEST_ASSERT_TRUE(out.source == lighting::Source::kEspNow);

  TEST_ASSERT_TRUE(q.pop(out));
  TEST_ASSERT_EQUAL_UINT8(7, out.channel);
  TEST_ASSERT_TRUE(out.action == lighting::Command::kBlink);
  TEST_ASSERT_TRUE(out.source == lighting::Source::kWeb);

  TEST_ASSERT_FALSE(q.pop(out));
  TEST_ASSERT_TRUE(q.empty());
}

void test_queue_full_and_drop_counter() {
  commands::CommandQueue q;
  for (uint32_t i = 0; i < commands::CommandQueue::kCapacity; ++i) {
    TEST_ASSERT_TRUE(q.push(makeCommand(static_cast<uint8_t>(i % 8),
                                        lighting::Command::kOn,
                                        lighting::Source::kDcc)));
  }
  TEST_ASSERT_EQUAL_UINT32(0, q.dropped());
  TEST_ASSERT_FALSE(q.push(makeCommand(0, lighting::Command::kOff,
                                       lighting::Source::kDcc)));
  TEST_ASSERT_FALSE(q.push(makeCommand(0, lighting::Command::kOff,
                                       lighting::Source::kDcc)));
  TEST_ASSERT_EQUAL_UINT32(2, q.dropped());

  commands::Command out{};
  TEST_ASSERT_TRUE(q.pop(out));
  TEST_ASSERT_EQUAL_UINT8(0, out.channel);
  TEST_ASSERT_TRUE(q.push(makeCommand(5, lighting::Command::kBlink,
                                      lighting::Source::kEspNow)));
}

void test_queue_wraparound_many_operations() {
  commands::CommandQueue q;
  commands::Command out{};
  std::deque<commands::Command> expected;
  uint32_t pushed = 0;
  uint32_t popped = 0;

  for (uint32_t i = 0; i < 1000; ++i) {
    const commands::Command cmd =
        makeCommand(static_cast<uint8_t>(i % 8), lighting::Command::kOn,
                    lighting::Source::kDcc);
    if (q.push(cmd)) {
      expected.push_back(cmd);
      ++pushed;
    } else {
      TEST_ASSERT_EQUAL_UINT32(commands::CommandQueue::kCapacity,
                               pushed - popped);
    }
    if ((i % 3) == 0) {
      if (q.pop(out)) {
        TEST_ASSERT_EQUAL_UINT8(expected.front().channel, out.channel);
        TEST_ASSERT_TRUE(expected.front().action == out.action);
        TEST_ASSERT_TRUE(expected.front().source == out.source);
        expected.pop_front();
        ++popped;
      }
    }
  }
  while (q.pop(out)) {
    TEST_ASSERT_EQUAL_UINT8(expected.front().channel, out.channel);
    expected.pop_front();
    ++popped;
  }
  TEST_ASSERT_EQUAL_UINT32(pushed, popped);
  TEST_ASSERT_TRUE(expected.empty());
  TEST_ASSERT_TRUE(q.empty());
}

void test_queue_reset() {
  commands::CommandQueue q;
  TEST_ASSERT_TRUE(q.push(makeCommand(1, lighting::Command::kOn,
                                      lighting::Source::kWeb)));
  q.reset();
  TEST_ASSERT_TRUE(q.empty());
  TEST_ASSERT_EQUAL_UINT32(0, q.dropped());
}

void test_map_dcc_accessory_base_range() {
  ilum::ConfigData cfg = dccConfig(100);
  commands::Command cmd{};

  TEST_ASSERT_TRUE(commands::mapDccAccessory(cfg, 100, true, cmd));
  TEST_ASSERT_EQUAL_UINT8(0, cmd.channel);
  TEST_ASSERT_TRUE(cmd.action == lighting::Command::kOn);
  TEST_ASSERT_TRUE(cmd.source == lighting::Source::kDcc);

  TEST_ASSERT_TRUE(commands::mapDccAccessory(cfg, 105, false, cmd));
  TEST_ASSERT_EQUAL_UINT8(5, cmd.channel);
  TEST_ASSERT_TRUE(cmd.action == lighting::Command::kOff);

  TEST_ASSERT_TRUE(commands::mapDccAccessory(cfg, 107, true, cmd));
  TEST_ASSERT_EQUAL_UINT8(7, cmd.channel);

  // Fuera del rango base..base+7.
  TEST_ASSERT_FALSE(commands::mapDccAccessory(cfg, 99, true, cmd));
  TEST_ASSERT_FALSE(commands::mapDccAccessory(cfg, 108, true, cmd));

  // Direccion base 2037 -> ultimo canal 2044.
  cfg = dccConfig(2037);
  TEST_ASSERT_TRUE(commands::mapDccAccessory(cfg, 2044, true, cmd));
  TEST_ASSERT_EQUAL_UINT8(7, cmd.channel);
  TEST_ASSERT_FALSE(commands::mapDccAccessory(cfg, 2045, true, cmd));
}

void test_map_dcc_rejected_in_espnow_mode() {
  ilum::ConfigData cfg = espNowConfig(1);
  commands::Command cmd{};
  TEST_ASSERT_FALSE(commands::mapDccAccessory(cfg, 1, true, cmd));
}

void test_map_espnow_channel_range() {
  ilum::ConfigData cfg = espNowConfig(11);
  commands::Command cmd{};

  TEST_ASSERT_TRUE(commands::mapEspNowChannel(cfg, 11, 1, cmd));
  TEST_ASSERT_EQUAL_UINT8(0, cmd.channel);
  TEST_ASSERT_TRUE(cmd.action == lighting::Command::kOn);
  TEST_ASSERT_TRUE(cmd.source == lighting::Source::kEspNow);

  TEST_ASSERT_TRUE(commands::mapEspNowChannel(cfg, 18, 2, cmd));
  TEST_ASSERT_EQUAL_UINT8(7, cmd.channel);
  TEST_ASSERT_TRUE(cmd.action == lighting::Command::kBlink);

  TEST_ASSERT_TRUE(commands::mapEspNowChannel(cfg, 13, 0, cmd));
  TEST_ASSERT_EQUAL_UINT8(2, cmd.channel);
  TEST_ASSERT_TRUE(cmd.action == lighting::Command::kOff);

  // IDs de otros nodos: se ignoran.
  TEST_ASSERT_FALSE(commands::mapEspNowChannel(cfg, 10, 1, cmd));
  TEST_ASSERT_FALSE(commands::mapEspNowChannel(cfg, 19, 1, cmd));
  TEST_ASSERT_FALSE(commands::mapEspNowChannel(cfg, 0, 1, cmd));

  // Accion invalida.
  TEST_ASSERT_FALSE(commands::mapEspNowChannel(cfg, 11, 3, cmd));
}

void test_map_espnow_rejected_in_dcc_mode() {
  ilum::ConfigData cfg = dccConfig(1);
  commands::Command cmd{};
  TEST_ASSERT_FALSE(commands::mapEspNowChannel(cfg, 1, 1, cmd));
}

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  UNITY_BEGIN();
  RUN_TEST(test_queue_fifo_order);
  RUN_TEST(test_queue_full_and_drop_counter);
  RUN_TEST(test_queue_wraparound_many_operations);
  RUN_TEST(test_queue_reset);
  RUN_TEST(test_map_dcc_accessory_base_range);
  RUN_TEST(test_map_dcc_rejected_in_espnow_mode);
  RUN_TEST(test_map_espnow_channel_range);
  RUN_TEST(test_map_espnow_rejected_in_dcc_mode);
  return UNITY_END();
}
