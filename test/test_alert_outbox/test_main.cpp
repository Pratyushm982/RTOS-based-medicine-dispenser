// Host tests for the alert outbox: nothing is lost when sending fails, retries
// back off, and only a full outbox drops (the oldest) alert.
#include <string.h>
#include <unity.h>

#include "alert_outbox.h"

using namespace core;

namespace {
AlertRecord rec(uint8_t slot) {
  AlertRecord a{};
  a.slot = slot;
  a.kind = 1;
  a.minute = 480;
  strcpy(a.reason, "window_over");
  return a;
}
}  // namespace

void setUp() {}
void tearDown() {}

void test_empty_has_nothing_due() {
  AlertOutbox box;
  TEST_ASSERT_NULL(box.due(0));
}

void test_sent_alert_is_removed() {
  AlertOutbox box;
  box.push(rec(3), 100);
  const AlertRecord *a = box.due(100);
  TEST_ASSERT_NOT_NULL(a);
  TEST_ASSERT_EQUAL_UINT8(3, a->slot);
  box.markSent();
  TEST_ASSERT_EQUAL_UINT8(0, box.size());
}

void test_failed_alert_retries_with_backoff() {
  AlertOutbox box(1000, 8000);
  box.push(rec(1), 0);
  box.markFailed(0);                           // 1st failure: wait 1 s
  TEST_ASSERT_NULL(box.due(999));
  TEST_ASSERT_NOT_NULL(box.due(1000));
  box.markFailed(1000);                        // 2nd: 2 s
  TEST_ASSERT_EQUAL_UINT64(3000, box.nextTryMs());
  box.markFailed(3000);                        // 3rd: 4 s
  TEST_ASSERT_EQUAL_UINT64(7000, box.nextTryMs());
  box.markFailed(7000);                        // 4th: 8 s (cap)
  box.markFailed(15000);                       // 5th: still 8 s
  TEST_ASSERT_EQUAL_UINT64(23000, box.nextTryMs());
  TEST_ASSERT_EQUAL_UINT8(5, box.attempts());
  TEST_ASSERT_EQUAL_UINT8(1, box.size());      // never thrown away
}

void test_wifi_down_then_up_delivers_in_order() {
  AlertOutbox box;
  box.push(rec(0), 0);
  box.push(rec(1), 10);
  box.markFailed(10);                          // WiFi down
  TEST_ASSERT_NULL(box.due(500));
  const AlertRecord *a = box.due(1010);        // WiFi back
  TEST_ASSERT_EQUAL_UINT8(0, a->slot);         // oldest first
  box.markSent();
  a = box.due(1010);
  TEST_ASSERT_EQUAL_UINT8(1, a->slot);
  box.markSent();
  TEST_ASSERT_EQUAL_UINT8(0, box.size());
}

void test_full_outbox_drops_oldest() {
  AlertOutbox box;
  for (uint8_t i = 0; i < AlertOutbox::CAPACITY + 2; ++i) box.push(rec(i), 0);
  TEST_ASSERT_EQUAL_UINT8(AlertOutbox::CAPACITY, box.size());
  TEST_ASSERT_EQUAL_UINT32(2, box.dropped());
  TEST_ASSERT_EQUAL_UINT8(2, box.due(0)->slot);  // 0 and 1 were dropped
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_empty_has_nothing_due);
  RUN_TEST(test_sent_alert_is_removed);
  RUN_TEST(test_failed_alert_retries_with_backoff);
  RUN_TEST(test_wifi_down_then_up_delivers_in_order);
  RUN_TEST(test_full_outbox_drops_oldest);
  return UNITY_END();
}
