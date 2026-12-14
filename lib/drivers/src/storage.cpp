#include "storage.h"

#include <Preferences.h>

namespace storage {

namespace {
constexpr const char *NS = "dispenser";
constexpr uint32_t MAGIC = 0x44495331;  // "DIS1": bump if a struct changes

template <typename T>
struct Box {
  uint32_t magic;
  T value;
};

// Each call opens its own handle; NVS does its own locking, so two tasks
// saving at the same moment is fine.
template <typename T>
bool load(const char *key, T &out) {
  Preferences p;
  if (!p.begin(NS, true)) return false;
  Box<T> b{};
  const size_t n = p.getBytes(key, &b, sizeof(b));
  p.end();
  if (n != sizeof(b) || b.magic != MAGIC) return false;
  out = b.value;
  return true;
}

template <typename T>
void save(const char *key, const T &v) {
  Preferences p;
  if (!p.begin(NS, false)) return;
  const Box<T> b{MAGIC, v};
  p.putBytes(key, &b, sizeof(b));
  p.end();
}
}  // namespace

bool loadClock(core::ClockState &out) { return load("clock", out); }
void saveClock(const core::ClockState &s) { save("clock", s); }
bool loadDose(core::DoseSnapshot &out) { return load("dose", out); }
void saveDose(const core::DoseSnapshot &s) { save("dose", s); }
bool loadTray(uint32_t &pos) { return load("tray", pos); }
void saveTray(uint32_t pos) { save("tray", pos); }

void eraseAll() {
  Preferences p;
  if (p.begin(NS, false)) {
    p.clear();
    p.end();
  }
}

}  // namespace storage
