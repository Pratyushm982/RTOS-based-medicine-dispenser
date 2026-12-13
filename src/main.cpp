// Phase 3: the medicine dispenser prototype.
//
// setup() only builds things: pins, the IPC objects (queues, event group,
// mutex) and the five tasks. After that FreeRTOS runs everything; Arduino's
// loop() is not used. Design: docs/design/architecture.md. Numbers:
// docs/design/taskset.csv. The Phase 1 two-task demo is kept in
// docs/learn/code/01-two-tasks.cpp.

#include <Arduino.h>

#include "config.h"
#include "ipc.h"
#include "log.h"
#include "tasks/alert_task.h"
#include "tasks/clock_task.h"
#include "tasks/exp_task.h"
#include "tasks/heartbeat_task.h"
#include "tasks/motor_task.h"
#include "tasks/pill_task.h"

namespace {

void makeTask(TaskFunction_t fn, const char *name, uint32_t prio, TaskHandle_t *handle) {
  // Every app task on core 1 (decision D16), so they compete for one CPU.
  const BaseType_t ok =
      xTaskCreatePinnedToCore(fn, name, STACK_BYTES, nullptr, prio, handle, APP_CORE);
  configASSERT(ok == pdPASS);
}

}  // namespace

void setup() {
  Serial.begin(115200);

  for (uint8_t p : {pins::LED_ALARM, pins::LED_ALERT, pins::TRACE_CLOCK, pins::TRACE_PILL,
                    pins::TRACE_MOTOR, pins::TRACE_ALERT, pins::TRACE_HEARTBEAT,
                    pins::TRACE_EXP}) {
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
  pinMode(pins::PILL_SENSOR, INPUT);  // the slide switch drives it HIGH or LOW

  ipc::init();  // queues, event group and mutex must exist before any task uses them

  Serial.printf("\r\nMedicine dispenser prototype. tick = %d Hz, 1 sim minute = %lu ms\r\n",
                configTICK_RATE_HZ, (unsigned long)MS_PER_SIM_MINUTE);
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
