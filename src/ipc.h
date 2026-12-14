// ipc.h: the ONLY way tasks talk to each other (no shared variables).
//
//   clock --DoseEvent--> q_pill --> pill --MotorCmd--> q_motor --> motor
//   motor --EVT_TRAY_READY (event group)--> pill
//   pill  --AlertMsg--> q_alert --> alert
//   button interrupt --task notification--> pill
//   heartbeat (serial commands) --core::Command--> q_clock_cmd --> clock
//   alert --core::AlertRecord--> q_net --> net (core 0) --HTTPS--> ntfy.sh --> phone
//   net (phone commands) --core::Command--> q_clock_cmd --> clock
//   clock, pill, net --status (mailbox, overwrite)--> mb_clock, mb_dose, mb_net --> ui (peek)
//   clock (RTC at boot), ui (OLED) --m_i2c mutex--> I2C bus
//   everyone --m_serial mutex--> Serial
#pragma once
#include <Arduino.h>
#include <freertos/event_groups.h>

#include "alert_outbox.h"  // core::AlertRecord (lib/core)
#include "command.h"       // core::Command (lib/core)
#include "config.h"   // EXP_* switches

struct DoseEvent {
  uint8_t  slot;         // 0..13
  uint32_t minute;       // simulated minute of the week it was due
  uint64_t boundaryMs;   // g_clock time (ms) at which that simulated minute started
};

struct MotorCmd {
  uint8_t slot;
};

enum AlertKind : uint8_t { ALERT_MISSED = 1 };

struct AlertMsg {
  uint8_t  slot;
  uint8_t  kind;
  uint32_t minute;
  char     reason[20];   // "window_over" or "next_dose_due"
};

// Mailbox contents: the latest status, overwritten each time (queue of length 1).
struct ClockStatus {
  uint32_t minute;
  uint16_t scheduleMask;
  int8_t   nextSlot;      // -1 = none enabled
  uint32_t minutesToNext;
};

struct DoseStatus {
  bool     active;
  uint8_t  slot;
  bool     silenced;
  uint32_t remainingMs;
  int8_t   lastSlot;      // -1 = none yet
  char     lastOutcome[16];
};

struct NetStatus {
  char     wifi[8];       // "off", "down", "up", "n/a"
  uint8_t  queued;        // alerts waiting in the outbox
  uint32_t sent;
  uint32_t failed;        // failed attempts (each is retried)
  uint32_t dropped;       // lost because the outbox was full
};

namespace ipc {

// Event group bits
constexpr EventBits_t EVT_TRAY_READY = 1 << 0;  // motor: tray is at the requested slot
constexpr EventBits_t EVT_DOSE_OPEN  = 1 << 1;  // clock sets on fire, pill clears on close
constexpr EventBits_t EVT_SENSOR_FORCE_EMPTY = 1 << 2;  // test hook `sensor empty` (D28)
constexpr EventBits_t EVT_SENSOR_FORCE_FULL  = 1 << 3;  // test hook `sensor full`
constexpr EventBits_t EVT_WIFI_DISABLED      = 1 << 4;  // test hook `wifi off`
constexpr EventBits_t EVT_STRESS             = 1 << 5;  // test hook `stress on` (Phase 9)

extern QueueHandle_t q_pill;    // DoseEvent, clock -> pill
extern QueueHandle_t q_motor;   // MotorCmd,  pill  -> motor
extern QueueHandle_t q_alert;   // AlertMsg,  pill  -> alert
extern QueueHandle_t q_clock_cmd; // core::Command (schedule change, status), heartbeat -> clock
extern QueueHandle_t mb_clock;    // ClockStatus mailbox, clock -> ui
extern QueueHandle_t mb_dose;     // DoseStatus mailbox,  pill  -> ui
extern QueueHandle_t q_net;       // core::AlertRecord, alert -> net
extern QueueHandle_t mb_net;      // NetStatus mailbox,  net   -> ui
extern EventGroupHandle_t events;
extern SemaphoreHandle_t m_serial;
extern SemaphoreHandle_t m_i2c;   // RTC + OLED share one I2C bus

// Task handles: set once in main.cpp, used for the button notification and the `stack` command.
extern TaskHandle_t h_clock, h_pill, h_motor, h_alert, h_heartbeat, h_ui, h_net;

// Create all queues / the event group / the mutex. Call before creating any task.
void init();

extern TaskHandle_t h_exp;  // only in the hog experiments

#ifdef EXP_PRIORITY_INVERSION
// EXPERIMENT ONLY: a shared "sensor bus" (think I2C) used by pill and heartbeat.
// Plain binary semaphore in EXP_PRIORITY_INVERSION, mutex in ..._FIX.
extern SemaphoreHandle_t bus_lock;
#endif

#ifdef EXP_GLOBAL_FLAG
// EXPERIMENT ONLY: a shared variable instead of q_pill. -1 = nothing pending.
extern volatile int g_pendingSlot;
extern volatile uint32_t g_pendingMinute;
extern volatile uint64_t g_pendingBoundaryMs;
#endif

}  // namespace ipc
