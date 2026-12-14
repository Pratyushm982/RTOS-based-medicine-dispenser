// secrets.example.h: template for include/secrets.h (which is gitignored).
//
//   1. Copy this file to include/secrets.h
//   2. Replace the topic names with long random ones (anyone who knows a
//      topic can read it), e.g. python -c "import secrets; print('rtosmed-' + secrets.token_hex(6))"
//   3. Set NTFY_ENABLED to 1
//   4. On your phone: install the ntfy app and subscribe to NTFY_ALERT_TOPIC.
//
// Without secrets.h the firmware still builds and runs; it just never sends.
#pragma once
#define NTFY_ENABLED 0
// Wokwi simulator: use "http://ntfy.sh" (TLS is too slow there, decision D31).
// A real ESP32: keep "https://ntfy.sh".
#define NTFY_SERVER "https://ntfy.sh"
#define NTFY_ALERT_TOPIC "rtosmed-CHANGE-ME"
#define NTFY_CMD_TOPIC "rtosmed-CHANGE-ME-cmd"
#define WIFI_SSID "Wokwi-GUEST"  // Wokwi's simulated access point (open, no password)
#define WIFI_PASS ""
#define WIFI_CHANNEL 6           // Wokwi-GUEST is on channel 6; saves a scan
