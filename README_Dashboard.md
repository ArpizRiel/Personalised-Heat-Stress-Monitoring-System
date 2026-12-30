## Dashboard and Telegram alerts

### Files
- `heat_stress_dashboard.html`: live web dashboard that reads MQTT data
- `telegram_alert.h`: sends Telegram warnings from the Arduino UNO R4 WiFi
- `telegram_test/telegram_test.ino`: standalone test for Wi-Fi and Telegram

### Run the dashboard
1. Download `heat_stress_dashboard.html` and open it in a browser (internet needed).
2. Press **Start demo data**, or publish JSON to `bitsydb/worker1` on `broker.hivemq.com`:

```json
{"hr":80,"spo2":98,"wbgt":26,"gas":80,"tilt":10,"temp":30,"rh":60,"level":0}
```

`level` is 0 (normal), 1 (warning) or 2 (danger).

### Test Telegram
Put `telegram_test.ino` and a copy of `telegram_alert.h` in the `telegram_test` folder, fill in your own Wi-Fi details, bot token and chat ID, then upload. Never commit real credentials.

### Status
- Dashboard tested with manually published MQTT messages.
- Telegram bot tested from a browser.
- Arduino code not yet tested on the board.

### Known limitation
The public HiveMQ broker is for testing only: anyone who knows the topic can read or send data.
