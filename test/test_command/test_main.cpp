// Host tests for the text command parser (serial monitor and phone).
#include <unity.h>

#include "command.h"
#include "schedule.h"

using namespace core;

void setUp() {}
void tearDown() {}

void test_simple_commands() {
  TEST_ASSERT_EQUAL(CmdType::Help, parseCommand("help").type);
  TEST_ASSERT_EQUAL(CmdType::Status, parseCommand("  STATUS  ").type);
  TEST_ASSERT_EQUAL(CmdType::Stack, parseCommand("stack").type);
  TEST_ASSERT_EQUAL(CmdType::Reboot, parseCommand("reboot\r").type);
  TEST_ASSERT_EQUAL(CmdType::None, parseCommand("   ").type);
  TEST_ASSERT_EQUAL(CmdType::Unknown, parseCommand("dance").type);
  TEST_ASSERT_EQUAL(CmdType::Unknown, parseCommand("status now please").type);
}

void test_enable_disable_targets() {
  Command c = parseCommand("disable tue_pm");
  TEST_ASSERT_EQUAL(CmdType::Disable, c.type);
  TEST_ASSERT_EQUAL_HEX16(1u << 3, c.mask);
  c = parseCommand("Enable WED");
  TEST_ASSERT_EQUAL(CmdType::Enable, c.type);
  TEST_ASSERT_EQUAL_HEX16(0x30, c.mask);        // WED_AM + WED_PM
  TEST_ASSERT_EQUAL_HEX16(schedule::PM_SLOTS, parseCommand("disable pm").mask);
  TEST_ASSERT_EQUAL_HEX16(schedule::ALL_SLOTS, parseCommand("enable all").mask);
  TEST_ASSERT_EQUAL(CmdType::Unknown, parseCommand("disable funday").type);
  TEST_ASSERT_EQUAL(CmdType::Unknown, parseCommand("disable").type);
}

void test_apply_to_mask() {
  uint16_t m = schedule::ALL_SLOTS;
  m = applyToMask(m, parseCommand("disable pm"));
  TEST_ASSERT_EQUAL_HEX16(schedule::AM_SLOTS, m);
  m = applyToMask(m, parseCommand("enable sun_pm"));
  TEST_ASSERT_EQUAL_HEX16(schedule::AM_SLOTS | (1u << 13), m);
  m = applyToMask(m, parseCommand("status"));   // not a schedule command: unchanged
  TEST_ASSERT_EQUAL_HEX16(schedule::AM_SLOTS | (1u << 13), m);
}

void test_test_hooks() {
  Command c = parseCommand("sensor empty");
  TEST_ASSERT_EQUAL(CmdType::Sensor, c.type);
  TEST_ASSERT_EQUAL_UINT8(1, c.arg);
  TEST_ASSERT_EQUAL_UINT8(2, parseCommand("sensor full").arg);
  TEST_ASSERT_EQUAL_UINT8(0, parseCommand("sensor auto").arg);
  TEST_ASSERT_EQUAL(CmdType::Unknown, parseCommand("sensor maybe").type);
  c = parseCommand("wifi off");
  TEST_ASSERT_EQUAL(CmdType::Wifi, c.type);
  TEST_ASSERT_EQUAL_UINT8(0, c.arg);
  TEST_ASSERT_EQUAL_UINT8(1, parseCommand("wifi on").arg);
  c = parseCommand("stress on");
  TEST_ASSERT_EQUAL(CmdType::Stress, c.type);
  TEST_ASSERT_EQUAL_UINT8(1, c.arg);
  TEST_ASSERT_EQUAL(CmdType::Unknown, parseCommand("stress max").type);
}

void test_null_and_long_words() {
  TEST_ASSERT_EQUAL(CmdType::None, parseCommand(nullptr).type);
  TEST_ASSERT_EQUAL(CmdType::Unknown, parseCommand("disable aaaaaaaaaaaaaaaaaaaaaaaaaaaa").type);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_simple_commands);
  RUN_TEST(test_enable_disable_targets);
  RUN_TEST(test_apply_to_mask);
  RUN_TEST(test_test_hooks);
  RUN_TEST(test_null_and_long_words);
  return UNITY_END();
}
