// command.h: text commands, from the serial monitor or from the phone (ntfy).
// One parser for both. The phone is only allowed status / enable / disable;
// the test hooks (sensor, wifi, stress) and reboot are serial-only.
//
//   help | status | stack | reboot
//   enable <what> | disable <what>     what = MON_AM ... SUN_PM | mon..sun | am | pm | all
//   sensor empty | sensor full | sensor auto    (test hook: override the pill sensor)
//   wifi on | wifi off                          (test hook: pretend WiFi dropped)
//   stress on | stress off                      (test hook: busy screen, fast polling)
#pragma once
#include <stdint.h>

namespace core {

enum class CmdType : uint8_t {
  None,     // empty line
  Unknown,  // could not parse
  Help,
  Status,
  Stack,
  Reboot,
  Enable,   // mask = slots to switch on
  Disable,  // mask = slots to switch off
  Sensor,   // arg: 0 = auto, 1 = force empty, 2 = force full
  Wifi,     // arg: 0 = off, 1 = on
  Stress,   // arg: 0 = off, 1 = on
};

struct Command {
  CmdType type = CmdType::None;
  uint16_t mask = 0;
  uint8_t arg = 0;
};

// Parse one line. Case and extra spaces do not matter.
Command parseCommand(const char *line);

// The schedule mask after applying an Enable/Disable command.
uint16_t applyToMask(uint16_t mask, const Command &c);

}  // namespace core
