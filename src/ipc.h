// ipc.h: the ONLY way tasks talk to each other (no shared variables).
//
//   clock --DoseEvent--> q_pill --> pill --MotorCmd--> q_motor --> motor
//   motor --EVT_TRAY_READY (event group)--> pill
//   pill  --AlertMsg--> q_alert --> alert
//   button interrupt --task notification--> pill
//   everyone --m_serial mutex--> Serial
#pragma once
#include <Arduino.h>
#include <freertos/event_groups.h>

#include "config.h"  // EXP_* switches

struct DoseEvent {
  uint8_t  slot;         // 0..13
  uint32_t minute;       // simulated minute of the week it was due
  uint32_t boundaryMs;   // real time (ms since boot) the simulated minute started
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

namespace ipc {

// Event group bits
constexpr EventBits_t EVT_TRAY_READY = 1 << 0;  // motor: tray is at the requested slot
constexpr EventBits_t EVT_DOSE_OPEN  = 1 << 1;  // clock sets on fire, pill clears on close

extern QueueHandle_t q_pill;    // DoseEvent, clock -> pill
extern QueueHandle_t q_motor;   // MotorCmd,  pill  -> motor
extern QueueHandle_t q_alert;   // AlertMsg,  pill  -> alert
extern EventGroupHandle_t events;
extern SemaphoreHandle_t m_serial;

// Task handles: set once in main.cpp, used for the button notification and the `stack` command.
extern TaskHandle_t h_clock, h_pill, h_motor, h_alert, h_heartbeat;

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
extern volatile uint32_t g_pendingBoundaryMs;
#endif

}  // namespace ipc
