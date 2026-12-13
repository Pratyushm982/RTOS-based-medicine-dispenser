#include "clock_task.h"

#include "../ipc.h"
#include "../log.h"
#include "../schedule.h"
#include "../trace.h"
#include "config.h"

namespace {

// Hand one dose to the pill task.
void fireDose(uint8_t slot, uint32_t minute, uint32_t boundaryMs) {
  // Mark "a dose is open" BEFORE sending, so the fast-forward check below can
  // never jump the clock while the pill task hasn't picked the dose up yet.
  xEventGroupSetBits(ipc::events, ipc::EVT_DOSE_OPEN);

  char when[16];
  schedule::formatMinute(minute, when, sizeof(when));
  logEvent("clock", "DOSE_FIRE slot=%u name=%s at=%s lag_ms=%lu", slot, schedule::slotName(slot),
           when, (unsigned long)(millis() - boundaryMs));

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

}  // namespace

void clockTask(void *) {
  const TickType_t startTick = xTaskGetTickCount();
  TickType_t lastWake = startTick;
  uint32_t offsetMin = 0;           // added by fast-forward
  uint32_t lastMinute = UINT32_MAX; // so the first loop counts as a "new minute"

  for (;;) {
    traceOn(pins::TRACE_CLOCK);

    const uint32_t elapsedMs = pdTICKS_TO_MS(xTaskGetTickCount() - startTick);
    const uint32_t minute =
        schedule::simMinute(START_MINUTE, offsetMin, elapsedMs, MS_PER_SIM_MINUTE);

    if (minute != lastMinute) {
      lastMinute = minute;
      const int slot = schedule::slotDueAt(minute);
      if (slot >= 0) {
        // Real time at which this simulated minute began (offset is in whole minutes).
        const uint32_t sinceBoot = millis() - elapsedMs;
        const uint32_t boundaryMs = sinceBoot + (elapsedMs / MS_PER_SIM_MINUTE) * MS_PER_SIM_MINUTE;
        fireDose(slot, minute, boundaryMs);
#ifdef EXP_DOUBLE_DOSE
        // EXPERIMENT: pretend the next slot is due in the very same instant.
        fireDose((slot + 1) % NUM_SLOTS, minute, boundaryMs);
#endif
      }
    }

    // Fast-forward: nothing is happening and the next dose is far away, so
    // jump to a few simulated minutes before it (the demo never waits 12 h).
    const bool doseOpen = xEventGroupGetBits(ipc::events) & ipc::EVT_DOSE_OPEN;
    if (!doseOpen) {
      const uint32_t toNext = schedule::minutesUntilNextSlot(minute);
      if (toNext > FAST_FORWARD_LEAD_MIN) {
        offsetMin += toNext - FAST_FORWARD_LEAD_MIN;
        const uint32_t now = (minute + toNext - FAST_FORWARD_LEAD_MIN) % schedule::MIN_PER_WEEK;
        char when[16];
        schedule::formatMinute(now, when, sizeof(when));
        logEvent("clock", "FAST_FORWARD to=%s (next dose in %lu sim min)", when,
                 (unsigned long)FAST_FORWARD_LEAD_MIN);
        lastMinute = now;  // the jumped-to minute has no dose in it
      }
    }

    traceOff(pins::TRACE_CLOCK);
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(PERIOD_CLOCK_MS));
  }
}
