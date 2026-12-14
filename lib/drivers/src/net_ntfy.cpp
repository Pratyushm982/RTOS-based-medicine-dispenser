#include "net_ntfy.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <string.h>

namespace ntfy {

namespace {
// HTTPS: we don't ship a CA bundle, so the server certificate is not checked
// (setInsecure). A real device must pin the CA (D27).
// HTTP ("http://" server): no TLS at all. Used in the Wokwi simulator, where
// the TLS handshake takes 12-25 s of simulated time and ntfy.sh resets it
// (mbedTLS error 0x0050, connection reset); see learn note 07.
void insecure(WiFiClientSecure &c) { c.setInsecure(); }
}  // namespace

int publish(const char *server, const char *topic, const char *title, const char *text,
            const char *tags, uint32_t timeoutMs) {
  WiFiClientSecure tls;
  insecure(tls);
  WiFiClient plain;
  const bool secure = strncmp(server, "https://", 8) == 0;
  HTTPClient http;
  char url[128];
  snprintf(url, sizeof(url), "%s/%s", server, topic);
  if (!(secure ? http.begin(tls, url) : http.begin(plain, url))) return -100;
  http.setTimeout(timeoutMs);
  http.setConnectTimeout(timeoutMs);
  http.addHeader("Title", title);
  if (tags && *tags) http.addHeader("Tags", tags);
  http.addHeader("Priority", "high");
  const int code = http.POST((uint8_t *)text, strlen(text));
  http.end();
  return code;
}

int poll(const char *server, const char *topic, char *lastId, size_t lastIdLen,
         MessageFn onMessage, void *ctx, uint32_t timeoutMs) {
  WiFiClientSecure tls;
  insecure(tls);
  WiFiClient plain;
  const bool secure = strncmp(server, "https://", 8) == 0;
  HTTPClient http;
  char url[160];
  snprintf(url, sizeof(url), "%s/%s/json?poll=1&since=%s", server, topic, lastId);
  if (!(secure ? http.begin(tls, url) : http.begin(plain, url))) return -100;
  http.setTimeout(timeoutMs);
  http.setConnectTimeout(timeoutMs);
  const int code = http.GET();
  if (code != 200) {
    http.end();
    return code < 0 ? code : -code;
  }
  // One JSON object per line.
  const String body = http.getString();
  http.end();
  int count = 0;
  int start = 0;
  while (start < (int)body.length()) {
    int end = body.indexOf('\n', start);
    if (end < 0) end = body.length();
    JsonDocument doc;
    if (end > start && !deserializeJson(doc, body.c_str() + start, end - start)) {
      const char *event = doc["event"] | "";
      if (strcmp(event, "message") == 0) {
        Message m{};
        strncpy(m.id, doc["id"] | "", sizeof(m.id) - 1);
        m.time = doc["time"] | 0;
        strncpy(m.text, doc["message"] | "", sizeof(m.text) - 1);
        strncpy(lastId, m.id, lastIdLen - 1);
        lastId[lastIdLen - 1] = '\0';
        onMessage(m, ctx);
        ++count;
      }
    }
    start = end + 1;
  }
  return count;
}

}  // namespace ntfy
