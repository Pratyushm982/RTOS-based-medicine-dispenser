#include "net_task.h"

#include <WiFi.h>
#include <string.h>

#include "../ipc.h"
#include "../log.h"
#include "../net_config.h"
#include "alert_outbox.h"
#include "command.h"
#include "config.h"
#include "net_ntfy.h"
#include "rtc_clock.h"
#include "schedule.h"

namespace {

constexpr uint32_t LOOP_MS = 250;
constexpr uint32_t RECONNECT_MS = 5000;   // try WiFi again this often while it is down
constexpr uint32_t POLL_MS = 5000;        // check for phone commands this often
constexpr uint32_t HTTP_TIMEOUT_MS = 8000;

uint64_t nowMs() { return g_clock.nowMs(); }

struct State {
  core::AlertOutbox outbox{1000, 30000};
  NetStatus st{};
  char lastId[24] = "";
  uint64_t lastPollMs = 0;
  uint64_t lastConnectTryMs = 0;
  bool wasUp = false;
};

void publishStatus(State &s, const char *wifi) {
  strncpy(s.st.wifi, wifi, sizeof(s.st.wifi) - 1);
  s.st.queued = s.outbox.size();
  s.st.dropped = s.outbox.dropped();
  xQueueOverwrite(ipc::mb_net, &s.st);
}

// ---- alerts --------------------------------------------------------------
void sendDueAlert(State &s) {
  const core::AlertRecord *a = s.outbox.due(nowMs());
  if (a == nullptr) return;
  char when[16], title[48], text[128];
  schedule::formatMinute(a->minute, when, sizeof(when));
  snprintf(title, sizeof(title), "Missed dose: %s", schedule::slotName(a->slot));
  snprintf(text, sizeof(text), "The %s dose (due %s) was not taken. Reason: %s.",
           schedule::slotName(a->slot), when, a->reason);
  const uint64_t t0 = nowMs();
  const int code = ntfy::publish(NTFY_SERVER, NTFY_ALERT_TOPIC, title, text, "pill,warning",
                                 HTTP_TIMEOUT_MS);
  const uint32_t tookMs = (uint32_t)(nowMs() - t0);
  if (code == 200) {
    ++s.st.sent;
    logEvent("net", "NTFY_SENT slot=%u name=%s http=200 took_ms=%lu attempts=%u", a->slot,
             schedule::slotName(a->slot), (unsigned long)tookMs, s.outbox.attempts() + 1);
    s.outbox.markSent();
  } else {
    ++s.st.failed;
    s.outbox.markFailed(nowMs());
    logEvent("net", "NTFY_FAIL slot=%u code=%d took_ms=%lu retry_in_ms=%lu", a->slot, code,
             (unsigned long)tookMs, (unsigned long)(s.outbox.nextTryMs() - nowMs()));
  }
}

// ---- commands from the phone ----------------------------------------------
void reply(const char *text) {
  ntfy::publish(NTFY_SERVER, NTFY_ALERT_TOPIC, "Dispenser", text, "robot", HTTP_TIMEOUT_MS);
}

void onPhoneMessage(const ntfy::Message &m, void *) {
  const core::Command c = core::parseCommand(m.text);
  logEvent("net", "PHONE_CMD text='%s'", m.text);
  char out[96];
  switch (c.type) {
    case core::CmdType::Enable:
    case core::CmdType::Disable:
      xQueueSend(ipc::q_clock_cmd, &c, pdMS_TO_TICKS(10));  // the clock owns the schedule
      snprintf(out, sizeof(out), "OK: %s", m.text);
      break;
    case core::CmdType::Status: {
      ClockStatus cs{};
      xQueuePeek(ipc::mb_clock, &cs, 0);
      char now[16];
      schedule::formatMinute(cs.minute, now, sizeof(now));
      snprintf(out, sizeof(out), "Now %s. Next %s in %lu min. Schedule 0x%04x.", now,
               cs.nextSlot >= 0 ? schedule::slotName((uint8_t)cs.nextSlot) : "none",
               (unsigned long)cs.minutesToNext, cs.scheduleMask);
      break;
    }
    default:
      // The phone may only change the schedule or ask for status.
      snprintf(out, sizeof(out), "Not allowed from the phone: '%s'. Try: status, enable/disable <slot|day|am|pm|all>",
               m.text);
      break;
  }
  reply(out);
}

void pollCommands(State &s) {
  if (s.lastId[0] == '\0') {
    // First poll: only messages from now on (unix seconds from the RTC).
    snprintf(s.lastId, sizeof(s.lastId), "%lu", (unsigned long)(nowMs() / 1000));
  }
  const int n = ntfy::poll(NTFY_SERVER, NTFY_CMD_TOPIC, s.lastId, sizeof(s.lastId),
                           onPhoneMessage, nullptr, HTTP_TIMEOUT_MS);
  if (n < 0) logEvent("net", "POLL_FAIL code=%d", n);
}

}  // namespace

void netTask(void *) {
  static State s;  // big-ish: keep it off the task stack
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);  // we decide when to retry
  publishStatus(s, NTFY_ENABLED ? "down" : "n/a");
  if (!NTFY_ENABLED) logEvent("net", "NTFY_DISABLED (no include/secrets.h): alerts stay local");

  TickType_t lastWake = xTaskGetTickCount();
  for (;;) {
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(LOOP_MS));

    // 1. New alerts from the alert task go into the outbox (never lost).
    core::AlertRecord rec;
    while (xQueueReceive(ipc::q_net, &rec, 0) == pdTRUE) {
      s.outbox.push(rec, nowMs());
      logEvent("net", "ALERT_QUEUED slot=%u queued=%u", rec.slot, s.outbox.size());
    }
    if (!NTFY_ENABLED) {
      while (s.outbox.due(nowMs())) s.outbox.markSent();  // nowhere to send
      publishStatus(s, "n/a");
      continue;
    }

    // 2. WiFi: test hook `wifi off`, else (re)connect without blocking.
    const bool disabled = xEventGroupGetBits(ipc::events) & ipc::EVT_WIFI_DISABLED;
    if (disabled) {
      if (WiFi.status() == WL_CONNECTED || s.wasUp) {
        WiFi.disconnect();
        s.wasUp = false;
        logEvent("net", "WIFI_OFF (test hook)");
      }
      publishStatus(s, "off");
      continue;
    }
    const bool up = WiFi.status() == WL_CONNECTED;
    if (up != s.wasUp) {
      s.wasUp = up;
      if (up) logEvent("net", "WIFI_UP ip=%s", WiFi.localIP().toString().c_str());
      else logEvent("net", "WIFI_DOWN");
    }
    if (!up) {
      if (s.lastConnectTryMs == 0 || nowMs() - s.lastConnectTryMs >= RECONNECT_MS) {
        s.lastConnectTryMs = nowMs();
        WiFi.disconnect();
        WiFi.begin(WIFI_SSID, WIFI_PASS, WIFI_CHANNEL);  // returns at once
      }
      publishStatus(s, "down");
      continue;
    }

    // 3. Online: deliver alerts first, then look for phone commands.
    sendDueAlert(s);
    const bool stress = xEventGroupGetBits(ipc::events) & ipc::EVT_STRESS;
    if (nowMs() - s.lastPollMs >= (stress ? STRESS_POLL_MS : POLL_MS)) {
      s.lastPollMs = nowMs();
      pollCommands(s);
    }
    publishStatus(s, "up");
  }
}
