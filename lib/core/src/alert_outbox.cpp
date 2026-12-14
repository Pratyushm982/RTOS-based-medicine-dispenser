#include "alert_outbox.h"

namespace core {

void AlertOutbox::push(const AlertRecord &a, uint64_t nowMs) {
  if (count_ == CAPACITY) {  // full: drop the oldest so the newest still gets out
    head_ = (head_ + 1) % CAPACITY;
    --count_;
    ++dropped_;
  }
  Item &it = items_[(head_ + count_) % CAPACITY];
  it.rec = a;
  it.nextTryMs = nowMs;
  it.attempts = 0;
  ++count_;
}

const AlertRecord *AlertOutbox::due(uint64_t nowMs) const {
  if (count_ == 0) return nullptr;
  const Item &it = items_[head_];
  return nowMs >= it.nextTryMs ? &it.rec : nullptr;
}

void AlertOutbox::markSent() {
  if (count_ == 0) return;
  head_ = (head_ + 1) % CAPACITY;
  --count_;
}

void AlertOutbox::markFailed(uint64_t nowMs) {
  if (count_ == 0) return;
  Item &it = items_[head_];
  if (it.attempts < 255) ++it.attempts;
  // 1 s, 2 s, 4 s, 8 s ... capped
  uint64_t backoff = firstBackoff_;
  for (uint8_t i = 1; i < it.attempts && backoff < maxBackoff_; ++i) backoff *= 2;
  if (backoff > maxBackoff_) backoff = maxBackoff_;
  it.nextTryMs = nowMs + backoff;
}

}  // namespace core
