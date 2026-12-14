#include "clock_task.h"

#include <string.h>

#include "../ipc.h"
#include "../log.h"
#include "../trace.h"
#include "config.h"
#include "dose_clock.h"
#include "rtc_clock.h"
#include "schedule.h"
#include "storage.h"

namespace {

// Hand one dose to the pill task.
void fireDose(uint8_t slot, uint32_t minute, uint64_t boundaryMs, uint32_t lateMin) {
  // Mark "a dose is open" BEFORE sending, so the fast-forward check can never
  // jump the clock while the pill task hasn't picked the dose up yet.
  xEventGroupSetBits(ipc::events, ipc::EVT_DOSE_OPEN);

  char when[16];
  schedule::formatMinute(minute, when, sizeof(when));
  logEvent("clock", "DOSE_FIRE slot=%u name=%s at=%s lag_ms=%lu late_min=%lu", slot,
           schedule::slotName(slot), when, (unsigned long)(g_clock.nowMs() - boundaryMs),
           (unsigned long)lateMin);

#ifdef EXP_GLOBAL_FLAG
  // EXPERIMENT: write to a shared variable instead of a queue. A second write
  // before the pill task reads it simply overwrites the first one.
  ipc::g_pendingMinute = minute;
  ipc::g_pendingBoundaryMs = boundaryMs;
  ipc::g_pendingSlot = slot;
#else
  const DoseEvent ev{slot, minute, boundaryMs};
  // Timeout 0: the clock must never wait. A full queue is logged, not waited on.
  if (xQueueSend(ipc::q_pill, &ev, 0) != pdTRUE) {
    logEvent("clock", "QUEUE_FULL q_pill slot=%u (dose dropped!)", slot);
  }
#endif
}

// A dose fell due so long ago (device off / clock starved) that ringing now is
// pointless: tell the family it was missed.
void reportLost(uint8_t slot, uint32_t minute) {
  AlertMsg msg{};
  msg.slot = slot;
  msg.kind = ALERT_MISSED;
  msg.minute = minute;
  strncpy(msg.reason, "missed_while_off", sizeof(msg.reason) - 1);
  logEvent("clock", "DOSE_LOST slot=%u name=%s", slot, schedule::slotName(slot));
  xQueueSend(ipc::q_alert, &msg, 0);
}

void printStatus(const core::DoseClock &dc) {
  char when[16];
  schedule::formatMinute(dc.minuteNow(), when, sizeof(when));
  logEvent("clock", "STATUS now=%s schedule_mask=0x%04x dose_open=%u", when,
           dc.schedule().mask(),
           (xEventGroupGetBits(ipc::events) & ipc::EVT_DOSE_OPEN) ? 1u : 0u);
}

// Schedule changes and status requests arrive through q_clock_cmd: only this
// task ever touches the schedule, so it needs no lock.
void handleCommands(core::DoseClock &dc) {
  core::Command c;
  while (xQueueReceive(ipc::q_clock_cmd, &c, 0) == pdTRUE) {
    if (c.type == core::CmdType::Status) {
      printStatus(dc);
    } else {
      const uint16_t before = dc.schedule().mask();
      dc.schedule().setMask(core::applyToMask(before, c));
      storage::saveClock(dc.state());
      logEvent("clock", "SCHEDULE_CHANGED mask=0x%04x (was 0x%04x)", dc.schedule().mask(),
               before);
    }
  }
}

// Latest status for the screen. A mailbox: the UI always sees the newest
// value, and the clock never waits (xQueueOverwrite cannot block).
void publishStatus(const core::DoseClock &dc) {
  ClockStatus st{};
  st.minute = dc.minuteNow();
  st.scheduleMask = dc.schedule().mask();
  st.nextSlot = -1;
  if (dc.schedule().any()) {
    st.minutesToNext = dc.schedule().minutesUntilNextSlot(st.minute);
    st.nextSlot = (int8_t)dc.schedule().slotDueAt(
        (st.minute + st.minutesToNext) % schedule::MIN_PER_WEEK);
  }
  xQueueOverwrite(ipc::mb_clock, &st);
}

}  // namespace

void clockTask(void *) {
  const core::ClockConfig cfg{MS_PER_SIM_MINUTE, FAST_FORWARD_LEAD_MIN, DOSE_WINDOW_SIM_MIN};
  core::DoseClock dc(g_clock, cfg, START_MINUTE);

  // After a reboot, carry on where we were: same simulated time, same schedule.
  core::ClockState saved{};
  if (storage::loadClock(saved)) {
    dc.restore(saved);
    char when[16];
    schedule::formatMinute(dc.minuteNow(), when, sizeof(when));
    logEvent("clock", "CLOCK_RESTORED now=%s schedule_mask=0x%04x", when, saved.scheduleMask);
  }

  TickType_t lastWake = xTaskGetTickCount();
  for (;;) {
    traceOn(pins::TRACE_CLOCK);
    handleCommands(dc);

    const bool doseOpen = xEventGroupGetBits(ipc::events) & ipc::EVT_DOSE_OPEN;
    const core::ClockTick t = dc.tick(doseOpen);

    if (t.lostSlot >= 0) reportLost((uint8_t)t.lostSlot, t.lostMinute);
    if (t.dueSlot >= 0) {
      fireDose((uint8_t)t.dueSlot, t.dueMinute, t.dueBoundaryMs, t.lateMin);
#ifdef EXP_DOUBLE_DOSE
      // EXPERIMENT: pretend the next slot is due in the very same instant.
      fireDose((uint8_t)((t.dueSlot + 1) % NUM_SLOTS), t.dueMinute, t.dueBoundaryMs, 0);
#endif
    }
    if (t.fastForwarded) {
      char when[16];
      schedule::formatMinute(t.minute, when, sizeof(when));
      logEvent("clock", "FAST_FORWARD to=%s (next dose in %lu sim min)", when,
               (unsigned long)FAST_FORWARD_LEAD_MIN);
    }
    // Save only when something happened (flash wears out; D26).
    if (t.dueSlot >= 0 || t.lostSlot >= 0 || t.fastForwarded) storage::saveClock(dc.state());
    publishStatus(dc);

    traceOff(pins::TRACE_CLOCK);
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(PERIOD_CLOCK_MS));
  }
}
