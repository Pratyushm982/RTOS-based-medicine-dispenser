#include "heartbeat_task.h"

#include <string.h>

#include "../exp.h"
#include "../ipc.h"
#include "../log.h"
#include "../trace.h"
#include "command.h"
#include "config.h"

namespace {

void printStacks() {
  struct Row {
    const char *name;
    TaskHandle_t h;
  };
  const Row rows[] = {{"clock", ipc::h_clock}, {"pill", ipc::h_pill}, {"motor", ipc::h_motor},
                      {"alert", ipc::h_alert}, {"heartbeat", ipc::h_heartbeat},
                      {"ui", ipc::h_ui}, {"net", ipc::h_net}};
  if (!serialLock()) return;
  Serial.printf("[t=%lu] [heartbeat] STACK free bytes (lowest ever) of %lu:\r\n",
                (unsigned long)millis(), (unsigned long)STACK_BYTES);
  for (const Row &r : rows) {
    // On the ESP32 the "high water mark" is in bytes: the least free stack seen so far.
    Serial.printf("    %-10s %5u\r\n", r.name, (unsigned)uxTaskGetStackHighWaterMark(r.h));
  }
  serialUnlock();
}

void handleCommand(const char *line) {
  const core::Command c = core::parseCommand(line);  // same parser the phone uses (lib/core)
  switch (c.type) {
    case core::CmdType::None:
      break;
    case core::CmdType::Stack:
      printStacks();
      break;
    case core::CmdType::Help:
      logEvent("heartbeat",
               "COMMANDS: status | stack | reboot | enable/disable <MON_AM..SUN_PM|mon..sun|am|pm|all>"
               " | sensor empty/full/auto | wifi off/on | stress on/off (test hooks)");
      break;
    case core::CmdType::Status:
    case core::CmdType::Enable:
    case core::CmdType::Disable:
      // The schedule belongs to the clock task: ask it, don't touch it.
      if (xQueueSend(ipc::q_clock_cmd, &c, pdMS_TO_TICKS(10)) != pdTRUE) {
        logEvent("heartbeat", "QUEUE_FULL q_clock_cmd");
      }
      break;
    case core::CmdType::Sensor: {
      // Test hook (D28): scripts can't move the slide switch, so they say it.
      xEventGroupClearBits(ipc::events, ipc::EVT_SENSOR_FORCE_EMPTY | ipc::EVT_SENSOR_FORCE_FULL);
      if (c.arg == 1) xEventGroupSetBits(ipc::events, ipc::EVT_SENSOR_FORCE_EMPTY);
      if (c.arg == 2) xEventGroupSetBits(ipc::events, ipc::EVT_SENSOR_FORCE_FULL);
      static const char *const MODE[3] = {"auto", "empty", "full"};
      logEvent("heartbeat", "SENSOR_OVERRIDE mode=%s", MODE[c.arg % 3]);
      break;
    }
    case core::CmdType::Wifi:
      // Test hook: pretend the WiFi dropped (the net task disconnects and stays off).
      if (c.arg == 0) xEventGroupSetBits(ipc::events, ipc::EVT_WIFI_DISABLED);
      else xEventGroupClearBits(ipc::events, ipc::EVT_WIFI_DISABLED);
      logEvent("heartbeat", "WIFI_OVERRIDE %s", c.arg ? "on" : "off");
      break;
    case core::CmdType::Stress:
      // Test hook: the screen task turns into a CPU hog and the net task polls fast.
      if (c.arg) xEventGroupSetBits(ipc::events, ipc::EVT_STRESS);
      else xEventGroupClearBits(ipc::events, ipc::EVT_STRESS);
      logEvent("heartbeat", "STRESS %s", c.arg ? "on" : "off");
      break;
    case core::CmdType::Reboot:
      logEvent("heartbeat", "REBOOT requested");
      Serial.flush();
      ESP.restart();
      break;
    default:
      logEvent("heartbeat", "UNKNOWN_COMMAND '%s' (try: help)", line);
      break;
  }
}

}  // namespace

void heartbeatTask(void *) {
  TickType_t lastWake = xTaskGetTickCount();
  char line[48];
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
