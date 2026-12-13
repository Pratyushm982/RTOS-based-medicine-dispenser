#include "exp_task.h"

#include "../exp.h"
#include "../log.h"
#include "../trace.h"
#include "config.h"

#ifdef EXP_HAS_HOG_TASK

void hogTask(void *) {
  TickType_t lastWake = xTaskGetTickCount();
#ifdef EXP_BAD_PRIORITIES
  // A "big status report" that someone gave a higher priority than the clock.
  vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(EXP_REPORT_FIRST_MS));
  for (;;) {
    traceOn(pins::TRACE_EXP);
    burnCpuMs(EXP_REPORT_BUSY_MS);  // formatting a huge report...
    traceOff(pins::TRACE_EXP);
    logEvent("report", "REPORT_DONE busy_ms=%lu (priority %lu, above the clock!)",
             (unsigned long)EXP_REPORT_BUSY_MS, (unsigned long)EXP_REPORT_PRIO);
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(EXP_REPORT_PERIOD_MS));
  }
#else  // EXP_PRIORITY_INVERSION
  // A medium-priority task that just wants a lot of CPU. It never touches the
  // shared bus, yet it can delay the high-priority pill task. That's the bug.
  vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(EXP_HOG_PERIOD_MS + EXP_HOG_OFFSET_MS));
  for (;;) {
    traceOn(pins::TRACE_EXP);
    burnCpuMs(EXP_HOG_BUSY_MS);
    traceOff(pins::TRACE_EXP);
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(EXP_HOG_PERIOD_MS));
  }
#endif
}

#endif  // EXP_HAS_HOG_TASK
