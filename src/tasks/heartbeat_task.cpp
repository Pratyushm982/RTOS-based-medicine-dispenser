#include "heartbeat_task.h"

#include <string.h>

#include "../exp.h"
#include "../ipc.h"
#include "../log.h"
#include "../trace.h"
#include "config.h"

namespace {

void printStacks() {
  struct Row {
    const char *name;
    TaskHandle_t h;
  };
  const Row rows[] = {{"clock", ipc::h_clock}, {"pill", ipc::h_pill}, {"motor", ipc::h_motor},
                      {"alert", ipc::h_alert}, {"heartbeat", ipc::h_heartbeat}};
  if (!serialLock()) return;
  Serial.printf("[t=%lu] [heartbeat] STACK free bytes (lowest ever) of %lu:\r\n",
                (unsigned long)millis(), (unsigned long)STACK_BYTES);
  for (const Row &r : rows) {
    // On the ESP32 the "high water mark" is in bytes: the least free stack seen so far.
    Serial.printf("    %-10s %5u\r\n", r.name, (unsigned)uxTaskGetStackHighWaterMark(r.h));
  }
  serialUnlock();
}

void handleCommand(const char *cmd) {
  if (strcmp(cmd, "stack") == 0) {
    printStacks();
  } else if (strcmp(cmd, "help") == 0 || strcmp(cmd, "?") == 0) {
    logEvent("heartbeat", "COMMANDS: stack = free stack per task, help = this list");
  } else if (cmd[0] != '\0') {
    logEvent("heartbeat", "UNKNOWN_COMMAND '%s' (try: help)", cmd);
  }
}

}  // namespace

void heartbeatTask(void *) {
  TickType_t lastWake = xTaskGetTickCount();
  char line[24];
  size_t len = 0;
  uint32_t beats = 0;

  for (;;) {
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(PERIOD_HEARTBEAT_MS));
    traceOn(pins::TRACE_HEARTBEAT);

#ifdef EXP_PRIORITY_INVERSION
    // EXPERIMENT: the low-priority heartbeat uses the shared bus for 30 ms.
    xSemaphoreTake(ipc::bus_lock, portMAX_DELAY);
    burnCpuMs(EXP_BUS_HOLD_MS);
    xSemaphoreGive(ipc::bus_lock);
#endif

    // Read whatever was typed into the serial monitor since last time.
    while (Serial.available()) {
      const char c = (char)Serial.read();
      if (c == '\r' || c == '\n') {
        line[len] = '\0';
        handleCommand(line);
        len = 0;
      } else if (len < sizeof(line) - 1) {
        line[len++] = c;
      }
    }

    if (++beats % 10 == 0) {
      logEvent("heartbeat", "ALIVE uptime_s=%lu free_heap=%lu", (unsigned long)(millis() / 1000),
               (unsigned long)ESP.getFreeHeap());
    }
    traceOff(pins::TRACE_HEARTBEAT);
  }
}
