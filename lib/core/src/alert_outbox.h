// alert_outbox.h: missed-dose alerts waiting to be delivered to the phone.
//
// WiFi can drop at any moment. An alert is never thrown away because sending
// failed: it stays in the outbox and is retried later, waiting a little longer
// after each failure (1 s, 2 s, 4 s ... up to maxBackoffMs). Only when the
// outbox is completely full is the OLDEST alert dropped, and that is counted.
#pragma once
#include <stdint.h>

namespace core {

struct AlertRecord {
  uint8_t  slot;
  uint8_t  kind;        // 1 = missed
  uint32_t minute;      // minute of the week it was due
  char     reason[20];  // "window_over", "next_dose_due", "missed_while_off"
};

class AlertOutbox {
 public:
  static constexpr uint8_t CAPACITY = 8;

  AlertOutbox(uint32_t firstBackoffMs = 1000, uint32_t maxBackoffMs = 30000)
      : firstBackoff_(firstBackoffMs), maxBackoff_(maxBackoffMs) {}

  // Add an alert; it may be sent straight away.
  void push(const AlertRecord &a, uint64_t nowMs);

  // The alert to try now, or nullptr (empty, or the front one is still backing off).
  const AlertRecord *due(uint64_t nowMs) const;

  void markSent();                 // front alert delivered: remove it
  void markFailed(uint64_t nowMs); // front alert failed: retry later

  uint8_t size() const { return count_; }
  uint32_t dropped() const { return dropped_; }
  uint8_t attempts() const { return count_ ? items_[head_].attempts : 0; }
  uint64_t nextTryMs() const { return count_ ? items_[head_].nextTryMs : 0; }

 private:
  struct Item {
    AlertRecord rec;
    uint64_t nextTryMs;
    uint8_t attempts;
  };
  Item items_[CAPACITY]{};
  uint8_t head_ = 0;
  uint8_t count_ = 0;
  uint32_t dropped_ = 0;
  uint32_t firstBackoff_;
  uint32_t maxBackoff_;
};

}  // namespace core
