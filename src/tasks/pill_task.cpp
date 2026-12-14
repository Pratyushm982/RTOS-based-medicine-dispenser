#include "pill_task.h"

#include <string.h>

#include "../ipc.h"
#include "../log.h"
#include "../trace.h"
#include "config.h"
#include "dose_tracker.h"
#include "pill_sensor.h"
#include "rtc_clock.h"
#include "schedule.h"
#include "storage.h"

namespace {

constexpr uint8_t BUZZER_CH = 0;  // LEDC (PWM) channel for the buzzer tone

// ---------------------------------------------------------------------------
// Button interrupt: as short as possible. It does not touch the buzzer or
// print anything; it only "rings the doorbell" of the pill task.
// ---------------------------------------------------------------------------
void IRAM_ATTR onButton() {
  BaseType_t higherPrioWoken = pdFALSE;
  vTaskNotifyGiveFromISR(ipc::h_pill, &higherPrioWoken);
  // If the pill task outranks whatever was running, switch to it right after the ISR.
  portYIELD_FROM_ISR(higherPrioWoken);
}

void buzzer(bool on) { ledcWriteTone(BUZZER_CH, on ? BUZZER_HZ : 0); }

void alarmOff() {
  buzzer(false);
  digitalWrite(pins::LED_ALARM, LOW);
}

// Get the next dose. Normally from the queue; in the EXP_GLOBAL_FLAG experiment
// by polling a shared variable (which is exactly what goes wrong).
bool receiveDose(DoseEvent &ev, TickType_t wait) {
#ifdef EXP_GLOBAL_FLAG
  const TickType_t start = xTaskGetTickCount();
  for (;;) {
    const int s = ipc::g_pendingSlot;
    if (s >= 0) {
      ipc::g_pendingSlot = -1;
      ev = DoseEvent{(uint8_t)s, ipc::g_pendingMinute, ipc::g_pendingBoundaryMs};
      return true;
    }
    if (wait == 0 || (xTaskGetTickCount() - start) >= wait) return false;
    vTaskDelay(pdMS_TO_TICKS(PERIOD_PILL_MS));
  }
#else
  return xQueueReceive(ipc::q_pill, &ev, wait) == pdTRUE;
#endif
}

void sendMissed(uint8_t slot, uint32_t minute, const char *reason) {
  AlertMsg msg{};
  msg.slot = slot;
  msg.kind = ALERT_MISSED;
  msg.minute = minute;
  strncpy(msg.reason, reason, sizeof(msg.reason) - 1);
  logEvent("pill", "DOSE_MISSED slot=%u name=%s reason=%s", slot, schedule::slotName(slot),
           reason);
  if (xQueueSend(ipc::q_alert, &msg, pdMS_TO_TICKS(10)) != pdTRUE) {
    logEvent("pill", "QUEUE_FULL q_alert slot=%u", slot);
  }
}

// Clear "dose open" only if no other dose is already waiting in the queue.
void markDoseClosed() {
  if (uxQueueMessagesWaiting(ipc::q_pill) == 0) {
    xEventGroupClearBits(ipc::events, ipc::EVT_DOSE_OPEN);
  }
}

// The pill sensor, unless a scripted test overrides it (`sensor empty|full`).
bool sensorEmpty() {
  const EventBits_t b = xEventGroupGetBits(ipc::events);
  const auto ov = (b & ipc::EVT_SENSOR_FORCE_EMPTY) ? pill_sensor::Override::ForceEmpty
                  : (b & ipc::EVT_SENSOR_FORCE_FULL) ? pill_sensor::Override::ForceFull
                                                      : pill_sensor::Override::Auto;
#ifdef EXP_PRIORITY_INVERSION
  // EXPERIMENT: the sensor sits on a bus shared with the heartbeat task.
  const uint32_t waitStart = millis();
  xSemaphoreTake(ipc::bus_lock, portMAX_DELAY);  // trace pin stays HIGH: still inside the job
  const bool empty = pill_sensor::isEmpty(ov);
  xSemaphoreGive(ipc::bus_lock);
  const uint32_t waited = millis() - waitStart;
  if (waited > 5) logEvent("pill", "BUS_WAIT ms=%lu", (unsigned long)waited);
  return empty;
#else
  return pill_sensor::isEmpty(ov);
#endif
}

// Status for the screen (mailbox: always the latest, never blocks).
int8_t s_lastSlot = -1;
char s_lastOutcome[16] = "";

void publish(const core::DoseTracker &t) {
  DoseStatus st{};
  st.active = t.active();
  st.slot = t.slot();
  st.silenced = t.silenced();
  st.remainingMs = t.remainingMs(g_clock.nowMs());
  st.lastSlot = s_lastSlot;
  strncpy(st.lastOutcome, s_lastOutcome, sizeof(st.lastOutcome) - 1);
  xQueueOverwrite(ipc::mb_dose, &st);
}

void remember(uint8_t slot, const char *outcome) {
  s_lastSlot = (int8_t)slot;
  strncpy(s_lastOutcome, outcome, sizeof(s_lastOutcome) - 1);
}

// Bring the compartment under the opening and wait for the motor.
void moveTray(uint8_t slot) {
  xEventGroupClearBits(ipc::events, ipc::EVT_TRAY_READY);
  const MotorCmd cmd{slot};
  xQueueSend(ipc::q_motor, &cmd, pdMS_TO_TICKS(10));
  traceOff(pins::TRACE_PILL);
  const EventBits_t bits =
      xEventGroupWaitBits(ipc::events, ipc::EVT_TRAY_READY, pdTRUE /*clear on exit*/,
                          pdTRUE /*all bits*/, pdMS_TO_TICKS(TRAY_TIMEOUT_MS));
  traceOn(pins::TRACE_PILL);
  if (!(bits & ipc::EVT_TRAY_READY)) logEvent("pill", "TRAY_TIMEOUT slot=%u", slot);
}

// Watch an open dose until it ends. Returns true if a NEW dose arrived while
// this one was open (rule D9); that dose is then stored in `next`.
bool supervise(core::DoseTracker &tracker, DoseEvent &next) {
  const uint8_t slot = tracker.slot();
  const uint32_t minute = tracker.minute();
  TickType_t lastWake = xTaskGetTickCount();
  traceOff(pins::TRACE_PILL);

  // Every 50 ms: read the inputs, let the tracker (lib/core) decide, act on it.
  for (;;) {
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(PERIOD_PILL_MS));
    traceOn(pins::TRACE_PILL);

    const bool pressed = ulTaskNotifyTake(pdTRUE, 0) > 0;  // the button ISR left a notification
    const bool nextArrived = receiveDose(next, 0);          // rule D9
    const bool empty = sensorEmpty();

    const core::DoseStep st = tracker.update(g_clock.nowMs(), empty, pressed, nextArrived);
    if (st.justSilenced) {
      logEvent("pill", "BUZZER_SILENCED slot=%u (dose still open)", slot);
      storage::saveDose(tracker.snapshot());
    }

    if (st.outcome == core::DoseOutcome::None) {
      buzzer(st.buzzerOn);
      publish(tracker);
      traceOff(pins::TRACE_PILL);
      continue;
    }

    alarmOff();
    if (st.outcome == core::DoseOutcome::Taken) {
      logEvent("pill", "DOSE_TAKEN slot=%u name=%s after_ms=%lu", slot, schedule::slotName(slot),
               (unsigned long)st.sinceAlarmMs);
    } else {
      sendMissed(slot, minute, core::outcomeName(st.outcome));
    }
    remember(slot, core::outcomeName(st.outcome));
    storage::saveDose(tracker.snapshot());  // active = 0: nothing to resume
    if (st.outcome != core::DoseOutcome::MissedNextDose) markDoseClosed();
    publish(tracker);
    traceOff(pins::TRACE_PILL);
    return nextArrived;
  }
}

// A new dose: tray, alarm, then supervise.
bool runDose(const DoseEvent &ev, core::DoseTracker &tracker, DoseEvent &next) {
  traceOn(pins::TRACE_PILL);
  logEvent("pill", "DOSE_OPEN slot=%u name=%s", ev.slot, schedule::slotName(ev.slot));
  moveTray(ev.slot);

  // Alarm on. Throw away button presses from before the alarm started.
  ulTaskNotifyTake(pdTRUE, 0);
  const bool startsEmpty = sensorEmpty();
  tracker.open(ev.slot, ev.minute, g_clock.nowMs(), startsEmpty);
  storage::saveDose(tracker.snapshot());
  digitalWrite(pins::LED_ALARM, HIGH);
  buzzer(true);
  logEvent("pill", "ALARM_ON slot=%u name=%s latency_ms=%lu", ev.slot,
           schedule::slotName(ev.slot), (unsigned long)(g_clock.nowMs() - ev.boundaryMs));
  if (startsEmpty) {
    logEvent("pill", "SENSOR_READS_EMPTY hint=slide_switch_LEFT_to_load_pills");
  }
  return supervise(tracker, next);
}

// After a reboot: an open dose carries on with the SAME window end.
bool resumeDose(const core::DoseSnapshot &snap, core::DoseTracker &tracker, DoseEvent &next) {
  traceOn(pins::TRACE_PILL);
  tracker.restore(snap);
  moveTray(snap.slot);  // usually 0 steps: the tray position was saved too
  ulTaskNotifyTake(pdTRUE, 0);
  digitalWrite(pins::LED_ALARM, HIGH);
  logEvent("pill", "DOSE_RESUMED slot=%u name=%s remaining_ms=%lu silenced=%u", snap.slot,
           schedule::slotName(snap.slot), (unsigned long)tracker.remainingMs(g_clock.nowMs()),
           snap.silenced);
  return supervise(tracker, next);
}

}  // namespace

void pillTask(void *) {
  ledcSetup(BUZZER_CH, BUZZER_HZ, 8);
  ledcAttachPin(pins::BUZZER, BUZZER_CH);
  alarmOff();

  core::DoseTracker tracker(core::DoseConfig{DOSE_WINDOW_SIM_MIN * MS_PER_SIM_MINUTE,
                                             TAKEN_STABLE_MS, BEEP_ON_MS, BEEP_CYCLE_MS});
  DoseEvent current{};
  DoseEvent next{};
  bool havePending = false;

  core::DoseSnapshot snap{};
  if (storage::loadDose(snap) && snap.active) havePending = resumeDose(snap, tracker, next);
  if (havePending) current = next;
  publish(tracker);

  for (;;) {
    if (!havePending) {
      // Idle: block here (0 % CPU) until the clock sends a dose.
      if (!receiveDose(current, portMAX_DELAY)) continue;
    }
    havePending = runDose(current, tracker, next);
    if (havePending) current = next;
  }
}

void pillAttachButton() {
  pinMode(pins::BUTTON, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(pins::BUTTON), onButton, FALLING);
}
