#include "alert_task.h"

#include "../ipc.h"
#include "../log.h"
#include "../schedule.h"
#include "../trace.h"
#include "config.h"

void alertTask(void *) {
  pinMode(pins::LED_ALERT, OUTPUT);
  digitalWrite(pins::LED_ALERT, LOW);

  for (;;) {
    AlertMsg msg;
    xQueueReceive(ipc::q_alert, &msg, portMAX_DELAY);  // sleep until a dose is missed

    traceOn(pins::TRACE_ALERT);
    char when[16];
    schedule::formatMinute(msg.minute, when, sizeof(when));
    if (serialLock()) {  // print the whole block in one go
      Serial.printf("[t=%lu] [alert] ==============================================\r\n",
                    (unsigned long)millis());
      Serial.printf("[t=%lu] [alert] ALERT: %s dose missed (due %s, reason=%s)\r\n",
                    (unsigned long)millis(), schedule::slotName(msg.slot), when, msg.reason);
      Serial.printf("[t=%lu] [alert] (Stage B sends this to the family's phone)\r\n",
                    (unsigned long)millis());
      Serial.printf("[t=%lu] [alert] ==============================================\r\n",
                    (unsigned long)millis());
      serialUnlock();
    }
    traceOff(pins::TRACE_ALERT);

    // Blink the red LED. Sleeping between blinks leaves the CPU to others.
    for (uint32_t i = 0; i < ALERT_BLINKS; ++i) {
      digitalWrite(pins::LED_ALERT, HIGH);
      vTaskDelay(pdMS_TO_TICKS(ALERT_BLINK_MS));
      digitalWrite(pins::LED_ALERT, LOW);
      vTaskDelay(pdMS_TO_TICKS(ALERT_BLINK_MS));
    }
    digitalWrite(pins::LED_ALERT, HIGH);  // stays on: "there is an unseen alert"
  }
}
