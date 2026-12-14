#include "ui_task.h"

#include <string.h>

#include "../exp.h"
#include "../ipc.h"
#include "../trace.h"
#include "config.h"
#include "display.h"
#include "rtc_clock.h"

void uiTask(void *) {
  pinMode(pins::PAGE_BUTTON, INPUT);  // external pull-down: HIGH = pressed
  uint8_t page = 0;
  bool wasDown = false;
  ClockStatus clk{};
  DoseStatus dose{};
  NetStatus net{};
  strcpy(net.wifi, "n/a");
  dose.lastSlot = -1;
  clk.nextSlot = -1;
  TickType_t lastWake = xTaskGetTickCount();

  for (;;) {
    const bool stress = xEventGroupGetBits(ipc::events) & ipc::EVT_STRESS;
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(stress ? STRESS_UI_PERIOD_MS : PERIOD_UI_MS));
    traceOn(pins::TRACE_UI);
    if (stress) burnCpuMs(STRESS_UI_BUSY_MS);  // a "heavy animation": pure CPU load

    // Page button: act on the press (edge), not while it is held.
    const bool down = digitalRead(pins::PAGE_BUTTON) == HIGH;
    if (down && !wasDown) page = (page + 1) % display::PAGES;
    wasDown = down;

    // Latest values from the mailboxes. Peek = read without removing, timeout 0.
    xQueuePeek(ipc::mb_clock, &clk, 0);
    xQueuePeek(ipc::mb_dose, &dose, 0);
    xQueuePeek(ipc::mb_net, &net, 0);

    ScreenData d{};
    d.minute = clk.minute;
    d.scheduleMask = clk.scheduleMask;
    d.nextSlot = clk.nextSlot;
    d.minutesToNext = clk.minutesToNext;
    d.doseActive = dose.active;
    d.doseSlot = dose.slot;
    d.doseRemainingS = (dose.remainingMs + 999) / 1000;
    d.silenced = dose.silenced;
    d.lastSlot = dose.lastSlot;
    d.lastOutcome = dose.lastOutcome;
    d.uptimeS = millis() / 1000;
    d.rtcOk = g_clock.hasRtc();
    d.rtcEpochS = (uint32_t)(g_clock.nowMs() / 1000);
    d.wifi = net.wifi;
    d.outboxSize = net.queued;
    d.alertsSent = net.sent;
    display::render(d, page);  // RAM only: no lock needed

    // The I2C transfer is the slow part (~1 KB). Hold the bus only for that.
    if (xSemaphoreTake(ipc::m_i2c, pdMS_TO_TICKS(100)) == pdTRUE) {
      display::show();
      xSemaphoreGive(ipc::m_i2c);
    }
    traceOff(pins::TRACE_UI);
  }
}
