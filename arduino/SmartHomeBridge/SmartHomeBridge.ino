// ESP32-WROOM-32 / ESP32 Dev Module. Chọn esp32 by Espressif Systems 3.3.5.
#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp_random.h>
#include <bootloader_random.h>
#include "Bridge.h"

constexpr char SSID[] = "SmartHome-STM32";
constexpr int RX2_PIN = 16;  // Nhận từ CN7.1, PA9 TX
constexpr int TX2_PIN = 17;  // Gửi tới CN7.2, PA10 RX
constexpr uint32_t UART_BAUD = 9600;
constexpr uint32_t GAP_MS = 100;

// Giữ mật khẩu qua các lần reset. Không ghi mật khẩu vào Git.
static bool loadPassword(String &key) {
  Preferences prefs;
  if (!prefs.begin("bridge", false)) return false;
  if (prefs.isKey("ap_key")) {
    key = prefs.getString("ap_key", "");
  } else {
    const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    char generated[17] = {};
    // Chỉ dùng nguồn entropy này trước khi khởi động Wi-Fi.
    bootloader_random_enable();
    for (int i = 0; i < 16; ++i) generated[i] = alphabet[esp_random() & 31];
    bootloader_random_disable();
    key = generated;
    if (prefs.putString("ap_key", key) != 16) key = "";
  }
  prefs.end();
  return key.length() == 16;
}

static void failSetup(const char *reason) {
  Serial.println(reason);
  Serial.println("Check board settings and press EN to retry.");
  while (true) delay(1000);
}

void setup() {
  Serial.begin(115200);
  Serial2.setRxBufferSize(2048);
  Serial2.begin(UART_BAUD, SERIAL_8N1, RX2_PIN, TX2_PIN);
  String key;
  if (!loadPassword(key)) failSetup("NVS error");
  WiFi.persistent(false);
  const IPAddress ip(192, 168, 4, 1);
  if (!WiFi.softAP(SSID, key.c_str(), 6, false, 1) ||
      !WiFi.softAPConfig(ip, ip, IPAddress(255, 255, 255, 0))) {
    failSetup("SoftAP error");
  }
  if (!startBridge()) failSetup("WebSocket server error");
  Serial.printf("SSID: %s\nWi-Fi password: %s\n", SSID, key.c_str());
  Serial.println("ws://192.168.4.1/ws | UART2 9600 8N1 | RX16 TX17");
}

void loop() {
  static line_t line = {};
  static uint32_t lastByte;
  static uint32_t lastReport;
  static uint32_t received, dropped;
  // Một dòng có thể đến qua nhiều lượt loop. Không chờ đủ dòng.
  if (line.n && millis() - lastByte >= GAP_MS) line.discard = true;
  for (int budget = 128; budget > 0 && Serial2.available(); --budget) {
    int b = Serial2.read();
    if (b < 0) break;
    lastByte = millis();
    if (feed(&line, uint8_t(b))) {
      ++received;
      if (!publishLine(line.data)) ++dropped;
    }
  }
  if (millis() - lastReport >= 5000) {
    Serial.printf("WiFi stations=%u | UART valid lines=%lu | queue drops=%lu\n",
                  unsigned(WiFi.softAPgetStationNum()), (unsigned long)received,
                  (unsigned long)dropped);
    lastReport = millis();
  }
  delay(1);
}
