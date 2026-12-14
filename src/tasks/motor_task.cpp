#include "motor_task.h"

#include "../exp.h"
#include "../ipc.h"
#include "../log.h"
#include "../trace.h"
#include "config.h"
#include "schedule.h"
#include "stepper.h"
#include "storage.h"

namespace {

uint32_t slotToStep(uint8_t slot) {
  return (slot * STEPS_PER_REV + NUM_SLOTS / 2) / NUM_SLOTS;  // rounded
}

}  // namespace

void motorTask(void *) {
  Stepper tray(pins::COIL, STEPS_PER_REV);
  tray.begin();

  // Where is the tray? After a reboot the saved position (the tray has no
  // home switch, so this is the only way to know).
  uint32_t saved = 0;
  if (storage::loadTray(saved)) {
    tray.setPosition(saved);
    logEvent("motor", "TRAY_RESTORED step=%lu", (unsigned long)saved);
  } else {
    tray.setPosition(slotToStep(TRAY_START_SLOT));
  }

  for (;;) {
    MotorCmd cmd;
    xQueueReceive(ipc::q_motor, &cmd, portMAX_DELAY);  // sleep until asked

    const uint32_t target = slotToStep(cmd.slot);
    // The tray only turns one way, so go forward (wrapping around).
    const uint32_t steps = (target + STEPS_PER_REV - tray.position()) % STEPS_PER_REV;

    for (uint32_t i = 0; i < steps; ++i) {
      traceOn(pins::TRACE_MOTOR);
      tray.step();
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
    tray.release();  // save power while waiting (a real 28BYJ-48 gets warm otherwise)

    traceOn(pins::TRACE_MOTOR);
    if (steps > 0) storage::saveTray(tray.position());
    logEvent("motor", "TRAY_AT slot=%u name=%s steps=%lu", cmd.slot, schedule::slotName(cmd.slot),
             (unsigned long)steps);
    xEventGroupSetBits(ipc::events, ipc::EVT_TRAY_READY);
    traceOff(pins::TRACE_MOTOR);
  }
}
