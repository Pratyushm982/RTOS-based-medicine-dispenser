#include "pill_task.h"

#include <string.h>

#include "../ipc.h"
#include "../log.h"
#include "../schedule.h"
#include "../trace.h"
#include "config.h"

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

void sendMissed(const DoseEvent &ev, const char *reason) {
  AlertMsg msg{};
  msg.slot = ev.slot;
  msg.kind = ALERT_MISSED;
  msg.minute = ev.minute;
  strncpy(msg.reason, reason, sizeof(msg.reason) - 1);
  logEvent("pill", "DOSE_MISSED slot=%u name=%s reason=%s", ev.slot,
           schedule::slotName(ev.slot), reason);
  if (xQueueSend(ipc::q_alert, &msg, pdMS_TO_TICKS(10)) != pdTRUE) {
    logEvent("pill", "QUEUE_FULL q_alert slot=%u", ev.slot);
  }
}

// Clear "dose open" only if no other dose is already waiting in the queue.
void markDoseClosed() {
  if (uxQueueMessagesWaiting(ipc::q_pill) == 0) {
    xEventGroupClearBits(ipc::events, ipc::EVT_DOSE_OPEN);
  }
}

// Run one dose from start to finish. Returns true if a NEW dose arrived while
// this one was open (rule D9); that dose is then stored in `next`.
bool runDose(const DoseEvent &ev, DoseEvent &next) {
  traceOn(pins::TRACE_PILL);
  logEvent("pill", "DOSE_OPEN slot=%u name=%s", ev.slot, schedule::slotName(ev.slot));

  // 1. Ask the motor to bring this compartment under the opening, and wait for it.
  xEventGroupClearBits(ipc::events, ipc::EVT_TRAY_READY);
  const MotorCmd cmd{ev.slot};
  xQueueSend(ipc::q_motor, &cmd, pdMS_TO_TICKS(10));
  traceOff(pins::TRACE_PILL);
  const EventBits_t bits =
      xEventGroupWaitBits(ipc::events, ipc::EVT_TRAY_READY, pdTRUE /*clear on exit*/,
                          pdTRUE /*all bits*/, pdMS_TO_TICKS(TRAY_TIMEOUT_MS));
  traceOn(pins::TRACE_PILL);
  if (!(bits & ipc::EVT_TRAY_READY)) logEvent("pill", "TRAY_TIMEOUT slot=%u", ev.slot);

  // 2. Alarm on. Throw away button presses from before the alarm started.
  ulTaskNotifyTake(pdTRUE, 0);
  digitalWrite(pins::LED_ALARM, HIGH);
  buzzer(true);
  const TickType_t alarmStart = xTaskGetTickCount();
  logEvent("pill", "ALARM_ON slot=%u name=%s latency_ms=%lu", ev.slot,
           schedule::slotName(ev.slot), (unsigned long)(millis() - ev.boundaryMs));

  const bool startsEmpty = digitalRead(pins::PILL_SENSOR) == SENSOR_EMPTY_LEVEL;
  if (startsEmpty) {
    logEvent("pill", "SENSOR_READS_EMPTY hint=slide_switch_LEFT_to_load_pills");
  }

  const TickType_t window = pdMS_TO_TICKS(DOSE_WINDOW_SIM_MIN * MS_PER_SIM_MINUTE);
  const uint32_t neededEmpty = TAKEN_STABLE_MS / PERIOD_PILL_MS;
  uint32_t emptyCount = 0;
  bool seenFull = !startsEmpty;  // "taken" = it was full, then became empty
  bool silenced = false;
  TickType_t lastWake = alarmStart;
  traceOff(pins::TRACE_PILL);

  // 3. Check every 50 ms until taken, missed, or a new dose arrives.
  for (;;) {
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(PERIOD_PILL_MS));
    traceOn(pins::TRACE_PILL);
    const TickType_t sinceAlarm = xTaskGetTickCount() - alarmStart;

    // Button pressed? (the ISR left us a notification)
    if (ulTaskNotifyTake(pdTRUE, 0) > 0 && !silenced) {
      silenced = true;
      buzzer(false);
      logEvent("pill", "BUZZER_SILENCED slot=%u (dose still open)", ev.slot);
    }
    if (!silenced) {
      // beep pattern: on for BEEP_ON_MS of every BEEP_CYCLE_MS
      buzzer(pdTICKS_TO_MS(sinceAlarm) % BEEP_CYCLE_MS < BEEP_ON_MS);
    }

    // Rule D9: next dose is due while this one is still open -> this one is missed.
    if (receiveDose(next, 0)) {
      alarmOff();
      sendMissed(ev, "next_dose_due");
      traceOff(pins::TRACE_PILL);
      return true;
    }

    // Pill sensor: needs to read "empty" for TAKEN_STABLE_MS in a row.
#ifdef EXP_PRIORITY_INVERSION
    // EXPERIMENT: the sensor sits on a bus shared with the heartbeat task.
    const uint32_t waitStart = millis();
    xSemaphoreTake(ipc::bus_lock, portMAX_DELAY);  // trace pin stays HIGH: still inside the job
    const bool empty = digitalRead(pins::PILL_SENSOR) == SENSOR_EMPTY_LEVEL;
    xSemaphoreGive(ipc::bus_lock);
    const uint32_t waited = millis() - waitStart;
    if (waited > 5) logEvent("pill", "BUS_WAIT ms=%lu", (unsigned long)waited);
#else
    const bool empty = digitalRead(pins::PILL_SENSOR) == SENSOR_EMPTY_LEVEL;
#endif
    if (!empty) {
      seenFull = true;
      emptyCount = 0;
    } else if (seenFull && ++emptyCount >= neededEmpty) {
      alarmOff();
      logEvent("pill", "DOSE_TAKEN slot=%u name=%s after_ms=%lu", ev.slot,
               schedule::slotName(ev.slot), (unsigned long)pdTICKS_TO_MS(sinceAlarm));
      markDoseClosed();
      traceOff(pins::TRACE_PILL);
      return false;
    }

    if (sinceAlarm >= window) {
      alarmOff();
      sendMissed(ev, "window_over");
      markDoseClosed();
      traceOff(pins::TRACE_PILL);
      return false;
    }
    traceOff(pins::TRACE_PILL);
  }
}

}  // namespace

void pillTask(void *) {
  ledcSetup(BUZZER_CH, BUZZER_HZ, 8);
  ledcAttachPin(pins::BUZZER, BUZZER_CH);
  alarmOff();

  DoseEvent current{};
  bool havePending = false;
  for (;;) {
    if (!havePending) {
      // Idle: block here (0 % CPU) until the clock sends a dose.
      if (!receiveDose(current, portMAX_DELAY)) continue;
    }
    DoseEvent next{};
    havePending = runDose(current, next);
    if (havePending) current = next;
  }
}

void pillAttachButton() {
  pinMode(pins::BUTTON, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(pins::BUTTON), onButton, FALLING);
}
