#include "motor_task.h"

#include "../exp.h"
#include "../ipc.h"
#include "../log.h"
#include "../schedule.h"
#include "../trace.h"
#include "config.h"

namespace {

// Full-step sequence for a 4-wire stepper, coil order A+, A-, B+, B-.
// (The real 28BYJ-48 + ULN2003 uses the same idea with its 4 inputs.)
constexpr uint8_t SEQ[4][4] = {
    {1, 0, 1, 0},
    {0, 1, 1, 0},
    {0, 1, 0, 1},
    {1, 0, 0, 1},
};

uint32_t slotToStep(uint8_t slot) {
  return (slot * STEPS_PER_REV + NUM_SLOTS / 2) / NUM_SLOTS;  // rounded
}

void writeCoils(uint8_t phase) {
  for (int i = 0; i < 4; ++i) digitalWrite(pins::COIL[i], SEQ[phase][i]);
}

void coilsOff() {
  for (int i = 0; i < 4; ++i) digitalWrite(pins::COIL[i], LOW);
}

}  // namespace

void motorTask(void *) {
  for (int i = 0; i < 4; ++i) pinMode(pins::COIL[i], OUTPUT);
  coilsOff();

  uint32_t position = slotToStep(TRAY_START_SLOT);  // in steps, 0..STEPS_PER_REV-1
  uint8_t phase = 0;

  for (;;) {
    MotorCmd cmd;
    xQueueReceive(ipc::q_motor, &cmd, portMAX_DELAY);  // sleep until asked

    const uint32_t target = slotToStep(cmd.slot);
    // The tray only turns one way, so go forward (wrapping around).
    const uint32_t steps = (target + STEPS_PER_REV - position) % STEPS_PER_REV;

    for (uint32_t i = 0; i < steps; ++i) {
      traceOn(pins::TRACE_MOTOR);
      phase = (phase + 1) & 3;
      writeCoils(phase);
      position = (position + 1) % STEPS_PER_REV;
#ifdef EXP_BUSY_MOTOR
      // EXPERIMENT: wait between steps by spinning. The CPU stays busy, so
      // every lower-priority task (alert, heartbeat, idle) is frozen meanwhile.
      burnCpuMs(EXP_BUSY_STEP_MS);
      traceOff(pins::TRACE_MOTOR);
#else
      traceOff(pins::TRACE_MOTOR);
      // Sleep between steps: the CPU is free for other tasks meanwhile.
      vTaskDelay(pdMS_TO_TICKS(STEP_DELAY_MS));
#endif
    }
    coilsOff();  // save power while waiting (a real 28BYJ-48 gets warm otherwise)

    traceOn(pins::TRACE_MOTOR);
    logEvent("motor", "TRAY_AT slot=%u name=%s steps=%lu", cmd.slot, schedule::slotName(cmd.slot),
             (unsigned long)steps);
    xEventGroupSetBits(ipc::events, ipc::EVT_TRAY_READY);
    traceOff(pins::TRACE_MOTOR);
  }
}
