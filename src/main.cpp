// The medicine dispenser (Stage B).
//
// setup() only builds things: pins, the RTC time, the screen, the IPC objects
// (queues, mailboxes, event group, mutexes) and the six tasks. After that FreeRTOS runs everything; Arduino's
// loop() is not used. Design: docs/design/architecture.md. Numbers:
// docs/design/taskset.csv. The Phase 1 two-task demo is kept in
// docs/learn/code/01-two-tasks.cpp.

#include <Arduino.h>
#include <Wire.h>

#include "config.h"
#include "ipc.h"
#include "display.h"
#include "log.h"
#include "pill_sensor.h"
#include "rtc_clock.h"
#include "storage.h"
#include "tasks/alert_task.h"
#include "tasks/clock_task.h"
#include "tasks/exp_task.h"
#include "tasks/heartbeat_task.h"
#include "tasks/motor_task.h"
#include "tasks/net_task.h"
#include "tasks/pill_task.h"
#include "tasks/ui_task.h"

namespace {

void makeTask(TaskFunction_t fn, const char *name, uint32_t prio, TaskHandle_t *handle,
              int core = APP_CORE, uint32_t stack = STACK_BYTES) {
  // Every dose task on core 1 (decision D16), so they compete for one CPU.
  // Only the network task goes to core 0, next to the WiFi stack (D27).
  const BaseType_t ok = xTaskCreatePinnedToCore(fn, name, stack, nullptr, prio, handle, core);
  configASSERT(ok == pdPASS);
}

}  // namespace

void setup() {
  Serial.begin(115200);

  for (uint8_t p : {pins::LED_ALARM, pins::LED_ALERT, pins::TRACE_CLOCK, pins::TRACE_PILL,
                    pins::TRACE_MOTOR, pins::TRACE_ALERT, pins::TRACE_HEARTBEAT,
                    pins::TRACE_EXP, pins::TRACE_UI}) {
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  pill_sensor::begin(pins::PILL_SENSOR, SENSOR_EMPTY_LEVEL);

  ipc::init();  // queues, event group and mutexes must exist before any task uses them

  // No task exists yet, so nobody else can be using the I2C bus here.
  const uint32_t t0 = millis();
  Wire.begin(pins::I2C_SDA, pins::I2C_SCL);
  const bool rtcOk = g_clock.begin();  // waits up to 1 s for the RTC's second to tick over
  const uint32_t t1 = millis();
  const bool oledOk = display::begin();
  const uint32_t t2 = millis();

  // A dose that was open before a reboot is still open. Tell the clock now,
  // before it runs, so it doesn't fast-forward past it.
  core::DoseSnapshot snap{};
  if (storage::loadDose(snap) && snap.active) xEventGroupSetBits(ipc::events, ipc::EVT_DOSE_OPEN);
  const uint32_t t3 = millis();

  Serial.printf("\r\nMedicine dispenser. tick = %d Hz, 1 sim minute = %lu ms\r\n",
                configTICK_RATE_HZ, (unsigned long)MS_PER_SIM_MINUTE);
  Serial.printf("BOOT rtc=%s epoch_s=%lu oled=%s resume_dose=%u\r\n", rtcOk ? "ok" : "MISSING",
                (unsigned long)(g_clock.nowMs() / 1000), oledOk ? "ok" : "MISSING",
                (unsigned)snap.active);
  Serial.printf("BOOT_TIMING start_ms=%lu rtc_ms=%lu oled_ms=%lu nvs_ms=%lu\r\n", (unsigned long)t0,
                (unsigned long)(t1 - t0), (unsigned long)(t2 - t1), (unsigned long)(t3 - t2));
#ifdef EXP_DOUBLE_DOSE
  Serial.println("EXPERIMENT: EXP_DOUBLE_DOSE (two doses fire at once)");
#endif
#ifdef EXP_GLOBAL_FLAG
  Serial.println("EXPERIMENT: EXP_GLOBAL_FLAG (clock -> pill through a shared variable)");
#endif
#ifdef EXP_BUSY_MOTOR
  Serial.println("EXPERIMENT: EXP_BUSY_MOTOR (motor spins the CPU between steps)");
#endif
#ifdef EXP_BAD_PRIORITIES
  Serial.println("EXPERIMENT: EXP_BAD_PRIORITIES (heavy report task above the clock)");
#endif
#ifdef EXP_PRIORITY_INVERSION_FIX
  Serial.println("EXPERIMENT: EXP_PRIORITY_INVERSION_FIX (shared bus guarded by a MUTEX)");
#elif defined(EXP_PRIORITY_INVERSION)
  Serial.println("EXPERIMENT: EXP_PRIORITY_INVERSION (shared bus guarded by a plain semaphore)");
#endif
  Serial.printf("Pill sensor reads %s. Slide LEFT = pills in, RIGHT = taken. Type 'help'.\r\n",
                digitalRead(pins::PILL_SENSOR) == SENSOR_EMPTY_LEVEL ? "EMPTY" : "FULL");

  // Lowest priority first, so each new task starts on an already-complete system.
  makeTask(netTask, "net", PRIO_NET, &ipc::h_net, NET_CORE, NET_STACK_BYTES);
  makeTask(uiTask, "ui", PRIO_UI, &ipc::h_ui);
  makeTask(heartbeatTask, "heartbeat", PRIO_HEARTBEAT, &ipc::h_heartbeat);
  makeTask(alertTask, "alert", PRIO_ALERT, &ipc::h_alert);
  makeTask(motorTask, "motor", PRIO_MOTOR, &ipc::h_motor);
  makeTask(pillTask, "pill", PRIO_PILL, &ipc::h_pill);
  pillAttachButton();  // needs h_pill for the notification
  makeTask(clockTask, "clock", PRIO_CLOCK, &ipc::h_clock);
#ifdef EXP_BAD_PRIORITIES
  makeTask(hogTask, "report", EXP_REPORT_PRIO, &ipc::h_exp);
#elif defined(EXP_PRIORITY_INVERSION)
  makeTask(hogTask, "hog", EXP_HOG_PRIO, &ipc::h_exp);
#endif
}

void loop() {
  // Arduino's loop() is itself a FreeRTOS task. We don't need it.
  vTaskDelete(nullptr);
}
