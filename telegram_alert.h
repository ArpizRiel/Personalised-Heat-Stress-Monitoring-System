// Telegram alerts for Arduino UNO R4 WiFi (WiFiS3).
// #include this AFTER TELEGRAM_TOKEN and TELEGRAM_CHAT_ID are defined.
#pragma once
#include <WiFiS3.h>

const unsigned long TG_COOLDOWN_MS = 20000;  // repeat while the alert continues
const unsigned long TG_RETRY_MS    = 5000;   // wait between attempts
const unsigned long TG_CLEAR_MS    = 10000;  // normal this long = alert is over

String tgEncode(const String &s) {
  String out;
  const char *hex = "0123456789ABCDEF";
  for (unsigned int i = 0; i < s.length(); i++) {
    uint8_t c = s[i];
    if (isalnum(c)) out += (char)c;
    else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
  }
  return out;
}

// Returns true only if Telegram accepted the message
bool sendTelegram(const String &text) {
  if (WiFi.status() != WL_CONNECTED) return false;
  WiFiSSLClient client;
  if (!client.connect("api.telegram.org", 443)) return false;

  String body = "chat_id=" + tgEncode(TELEGRAM_CHAT_ID) + "&text=" + tgEncode(text);
  client.print("POST /bot");
  client.print(TELEGRAM_TOKEN);
  client.println("/sendMessage HTTP/1.1");
  client.println("Host: api.telegram.org");
  client.println("Content-Type: application/x-www-form-urlencoded");
  client.print("Content-Length: ");
  client.println(body.length());
  client.println("Connection: close");
  client.println();
  client.print(body);

  client.setTimeout(5000);
  String status = client.readStringUntil('\n');
  client.stop();
  bool ok = status.indexOf(" 200") > 0;
  if (!ok) Serial.println("Telegram failed: " + status);
  return ok;
}

// Call every loop. level: 0 normal, 1 warning, 2 danger
void updateTelegram(int level, const String &reasons) {
  static int sentLevel = 0;
  static unsigned long lastSent = 0, lastTry = 0, clearSince = 0;
  static bool tried = false;
  unsigned long now = millis();

  if (level == 0) {
    if (clearSince == 0) clearSince = now;
    if (now - clearSince >= TG_CLEAR_MS) sentLevel = 0;
    return;
  }
  clearSince = 0;

  if (level <= sentLevel && now - lastSent < TG_COOLDOWN_MS) return;
  if (tried && now - lastTry < TG_RETRY_MS) return;

  tried = true;
  lastTry = now;
  String msg = String(level == 2 ? "DANGER" : "WARNING") + " - worker 1: " + reasons;
  if (sendTelegram(msg)) {
    sentLevel = level;
    lastSent = millis();
  }
}
