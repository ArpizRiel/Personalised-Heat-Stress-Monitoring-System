// Telegram test for UNO R4 WiFi. Fill in the four values below.
#include <WiFiS3.h>

const char* WIFI_SSID        = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD    = "YOUR_WIFI_PASSWORD";
const char* TELEGRAM_TOKEN   = "YOUR_BOT_TOKEN";
const char* TELEGRAM_CHAT_ID = "YOUR_CHAT_ID";

#include "telegram_alert.h"

void setup() {
  Serial.begin(115200);
  delay(2000);
  Serial.print("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED || WiFi.localIP() == IPAddress(0, 0, 0, 0)) {
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    delay(5000);
    Serial.print(".");
  }
  Serial.println(" connected");
  bool ok = sendTelegram("Test from the BitsyDB board");
  Serial.println(ok ? "Message sent" : "Message not sent");
}

void loop() {}
