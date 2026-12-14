#include "command.h"

#include <ctype.h>
#include <string.h>

#include "schedule.h"

namespace core {

namespace {

// Copy the next word (lower-cased) into `out`; returns the rest of the line.
const char *nextWord(const char *p, char *out, size_t len) {
  while (*p && isspace((unsigned char)*p)) ++p;
  size_t n = 0;
  while (*p && !isspace((unsigned char)*p)) {
    if (n + 1 < len) out[n++] = (char)tolower((unsigned char)*p);
    ++p;
  }
  out[n] = '\0';
  return p;
}

// Slot set named by a word, or -1.
int32_t targetMask(const char *w) {
  if (strcmp(w, "all") == 0) return schedule::ALL_SLOTS;
  if (strcmp(w, "am") == 0) return schedule::AM_SLOTS;
  if (strcmp(w, "pm") == 0) return schedule::PM_SLOTS;
  static const char *const DAYS[7] = {"mon", "tue", "wed", "thu", "fri", "sat", "sun"};
  for (int d = 0; d < 7; ++d) {
    if (strcmp(w, DAYS[d]) == 0) return 3 << (2 * d);  // that day's AM + PM
  }
  const int s = schedule::slotFromName(w);
  return s >= 0 ? (int32_t)(1u << s) : -1;
}

}  // namespace

Command parseCommand(const char *line) {
  Command c;
  if (line == nullptr) return c;
  char w1[16], w2[16], w3[16];
  const char *p = nextWord(line, w1, sizeof(w1));
  p = nextWord(p, w2, sizeof(w2));
  nextWord(p, w3, sizeof(w3));

  if (w1[0] == '\0') return c;  // empty line
  c.type = CmdType::Unknown;
  if (w3[0] != '\0') return c;  // never more than two words

  const bool one = w2[0] == '\0';
  if (one) {
    if (strcmp(w1, "help") == 0 || strcmp(w1, "?") == 0) c.type = CmdType::Help;
    else if (strcmp(w1, "status") == 0) c.type = CmdType::Status;
    else if (strcmp(w1, "stack") == 0) c.type = CmdType::Stack;
    else if (strcmp(w1, "reboot") == 0) c.type = CmdType::Reboot;
    return c;
  }

  if (strcmp(w1, "enable") == 0 || strcmp(w1, "disable") == 0) {
    const int32_t m = targetMask(w2);
    if (m < 0) return c;
    c.type = w1[0] == 'e' ? CmdType::Enable : CmdType::Disable;
    c.mask = (uint16_t)m;
  } else if (strcmp(w1, "sensor") == 0) {
    if (strcmp(w2, "auto") == 0) c.arg = 0;
    else if (strcmp(w2, "empty") == 0) c.arg = 1;
    else if (strcmp(w2, "full") == 0) c.arg = 2;
    else return c;
    c.type = CmdType::Sensor;
  } else if (strcmp(w1, "wifi") == 0 || strcmp(w1, "stress") == 0) {
    if (strcmp(w2, "off") == 0) c.arg = 0;
    else if (strcmp(w2, "on") == 0) c.arg = 1;
    else return c;
    c.type = w1[0] == 'w' ? CmdType::Wifi : CmdType::Stress;
  }
  return c;
}

uint16_t applyToMask(uint16_t mask, const Command &c) {
  if (c.type == CmdType::Enable) return (mask | c.mask) & schedule::ALL_SLOTS;
  if (c.type == CmdType::Disable) return (mask & ~c.mask) & schedule::ALL_SLOTS;
  return mask;
}

}  // namespace core
