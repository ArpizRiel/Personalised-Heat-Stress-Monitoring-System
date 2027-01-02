// BitsyDB Heat Stress Monitor - Arduino UNO R4 WiFi (Built-in Web Server)
// Team Member : 
// 1.MOHAMAD HAIRIEL HAFFIZ BIN MAT RODZI - 229200
// 2.IKMAL HADI BIN MOHD SANI - 230911
// 3.MOHAMED IBRAHIM ABDULRAHMAN AHMED ELTIGANI - 226911
// 4.MUHAMMAD NAJMI IZUDDIN BIN ZAKARIA - 229002
//
// Libraries: "Adafruit BME280 Library" and
// "SparkFun MAX3010x Pulse and Proximity Sensor Library"
// Display: also install "Adafruit ST7735 and ST7789 Library" (and "Adafruit GFX")
// (WiFiS3.h and Arduino_LED_Matrix.h are pre-installed with UNO R4 WiFi)

#include <Wire.h>
#include <WiFiS3.h>
#include <Adafruit_BME280.h>
#include "MAX30105.h"
#include "heartRate.h"
#include "Arduino_LED_Matrix.h"
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>

// ---- WiFi Credentials ----
const char WIFI_SSID[] = "WIFI_SSID";
const char WIFI_PASS[] = "WIFI_Password";

WiFiServer server(80);
const char* TELEGRAM_TOKEN = "YOUR_BOT_TOKEN";
const char* TELEGRAM_CHAT_ID = "YOUR_CHAT_ID";
#include "telegram_alert.h"

// ---- Pins & Hardware ----
const int GAS_PIN = A0, LED_PIN = 7, BUZZER_PIN = 8, MOTOR_PIN = 9;
const int BUZZER_ON = LOW, BUZZER_OFF = HIGH;  // active-LOW buzzer
const byte MPU_ADDR = 0x68;

// ---- Thresholds ----
const float GAS_WARN = 1000, GAS_DANGER = 2000;   // ppm (estimate)
const int   HR_WARN = 100,   HR_DANGER = 120;     // bpm
const float TILT_WARN = 30,  TILT_DANGER = 89;    // degrees (>89 starts 30s timer)
const float TEMP_WARN = 32,  TEMP_DANGER = 38;    // deg C
const unsigned long TILT_DANGER_TIME = 30000;     // 30 seconds in ms

Adafruit_BME280 bme;
MAX30105 pulse;
ArduinoLEDMatrix matrix;

// ---- TFT display (SDA -> D11, SCL -> D13, through 74HC4050) ----
const int TFT_CS = 10, TFT_DC = 6, TFT_RST = 5;
Adafruit_ST7789 tft(TFT_CS, TFT_DC, TFT_RST);
String shown[8];   // what is on each line now

const uint32_t MATRIX_ALL_ON[]  = { 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF };
const uint32_t MATRIX_ALL_OFF[] = { 0x00000000, 0x00000000, 0x00000000 };

bool bmeOK = false, maxOK = false, mpuOK = false;

float cleanRs = 1;
float refX = 0, refY = 0, refZ = 1;
int bpm = 0;

// Latest readings shared with the web server
float latestGas = 0, latestTilt = 0, latestTemp = 0;
bool latestTiltOK = false, latestBuzzer = false, latestMotor = false;
int currentLevel = 0;
String latestReason = "All OK";
unsigned long tiltElapsed = 0;
bool isTiltedOver89 = false;
unsigned long tiltDangerStart = 0;

unsigned long lastBeat = 0, lastPrint = 0, lastMatrixToggle = 0;
bool matrixState = false;

// HTML Dashboard served directly by the UNO R4 WiFi
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>BitsyDB Heat Stress Monitor</title>
<style>
  body{font-family:system-ui,sans-serif;background:#0f172a;color:#f8fafc;margin:0;padding:16px}
  h1{font-size:1.3rem;margin:0 0 12px;display:flex;align-items:center;justify-content:space-between}
  .badge{padding:6px 14px;border-radius:999px;font-weight:700;font-size:.9rem}
  .NORMAL{background:#16a34a;color:#fff}
  .WARNING{background:#f59e0b;color:#0f172a}
  .DANGER{background:#dc2626;color:#fff;animation:blink .6s infinite alternate}
  @keyframes blink{from{opacity:1}to{opacity:.5}}
  .grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(145px,1fr));gap:12px;margin-bottom:12px}
  .card{background:#1e293b;border:1px solid #334155;border-radius:12px;padding:14px}
  .label{color:#94a3b8;font-size:.8rem;margin-bottom:4px}
  .val{font-size:1.6rem;font-weight:700}
  .sub{font-size:.85rem;color:#cbd5e1;margin-top:8px}
  .ok{color:#4ade80}.bad{color:#f87171}
</style>
</head>
<body>
  <h1>
    <span>BitsyDB Monitor</span>
    <span id="status" class="badge NORMAL">NORMAL</span>
  </h1>
  <div class="grid">
    <div class="card"><div class="label">Gas (MQ-135)</div><div class="val"><span id="gas">--</span> ppm</div></div>
    <div class="card"><div class="label">Heart Rate (MAX30102)</div><div class="val"><span id="hr">--</span> bpm</div></div>
    <div class="card"><div class="label">Tilt (MPU6050)</div><div class="val"><span id="tilt">--</span>&deg;</div></div>
    <div class="card"><div class="label">Temp (BME280)</div><div class="val"><span id="temp">--</span> &deg;C</div></div>
  </div>
  <div class="card">
    <div class="label">Reason</div>
    <div id="reason" style="font-size:1.05rem;font-weight:600">Connecting...</div>
    <div class="sub">
      Buzzer: <b id="buz">--</b> |
      Vibration: <b id="mot">--</b> |
      Tilt Timer: <b id="tt">0/30s</b>
    </div>
    <div class="sub">
      Sensors:
      BME280 <span id="s_bme" class="bad">--</span> |
      MAX30102 <span id="s_max" class="bad">--</span> |
      MPU6050 <span id="s_mpu" class="bad">--</span>
    </div>
  </div>
<script>
async function poll(){
  try{
    const r=await fetch('/data');
    const d=await r.json();
    document.getElementById('gas').textContent=d.gas;
    document.getElementById('hr').textContent=d.hr>0?d.hr:'--';
    document.getElementById('tilt').textContent=d.tiltOK?d.tilt:'--';
    document.getElementById('temp').textContent=d.bmeOK?d.temp.toFixed(1):'--';
    const st=document.getElementById('status');
    st.textContent=d.status;
    st.className='badge '+d.status;
    document.getElementById('reason').textContent=d.reason;
    document.getElementById('buz').textContent=d.buzzer?'ON':'OFF';
    document.getElementById('mot').textContent=d.motor?'ON':'OFF';
    document.getElementById('tt').textContent=d.tiltSec+'/30s';
    const setS=(id,ok)=>{const e=document.getElementById(id);e.textContent=ok?'OK':'MISSING';e.className=ok?'ok':'bad';};
    setS('s_bme',d.bmeOK);setS('s_max',d.maxOK);setS('s_mpu',d.mpuOK);
  }catch(e){}
}
poll();
setInterval(poll,1000);
</script>
</body>
</html>
)rawliteral";

float gasRs() {
  int raw = constrain(analogRead(GAS_PIN), 1, 1022);
  return (1023.0 - raw) / raw;
}

bool readAccel(float &x, float &y, float &z) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)MPU_ADDR, 6) != 6) return false;
  int16_t v[3];
  for (int i = 0; i < 3; i++) {
    int hi = Wire.read();
    int lo = Wire.read();
    v[i] = (hi << 8) | lo;
  }
  x = v[0]; y = v[1]; z = v[2];
  return true;
}

// Redraw a line only when its text changes (keeps the loop fast)
void showLine(int line, int y, int size, uint16_t color, String text) {
  if (shown[line] == text) return;
  shown[line] = text;
  tft.fillRect(0, y, 240, size * 8, ST77XX_BLACK);
  tft.setCursor(0, y);
  tft.setTextSize(size);
  tft.setTextColor(color);
  tft.print(text);
}

void updateDisplay() {
  uint16_t color = currentLevel == 2 ? ST77XX_RED : currentLevel == 1 ? ST77XX_YELLOW : ST77XX_GREEN;
  String status = currentLevel == 2 ? "DANGER" : currentLevel == 1 ? "WARNING" : "NORMAL";

  showLine(0, 5,   4, color, status);
  showLine(1, 50,  3, ST77XX_WHITE, "Gas  " + String(latestGas, 0) + " ppm");
  showLine(2, 80,  3, ST77XX_WHITE, "HR   " + (bpm ? String(bpm) : String("--")) + " bpm");
  showLine(3, 110, 3, ST77XX_WHITE, "Tilt " + (latestTiltOK ? String(latestTilt, 0) : String("--")) + " deg");
  showLine(4, 140, 3, ST77XX_WHITE, "Temp " + (bmeOK ? String(latestTemp, 1) : String("--")) + " C");
  showLine(5, 175, 2, ST77XX_CYAN, String("Buz:") + (latestBuzzer ? "ON" : "OFF") + "  Vib:" + (latestMotor ? "ON" : "OFF"));

  String reason = latestReason;
  reason.replace("\xC2\xB0", "");  // the screen cannot draw the degree symbol
  if (!bmeOK || !maxOK || !mpuOK) reason += " (sensor missing)";
  if (shown[6] != reason) {
    shown[6] = reason;
    tft.fillRect(0, 200, 240, 40, ST77XX_BLACK);
    tft.setCursor(0, 200);
    tft.setTextSize(1);
    tft.setTextColor(color);
    tft.print(reason);
  }
}

void updateMatrixFlash(int level) {
  if (level == 0) {
    if (matrixState) {
      matrix.loadFrame(MATRIX_ALL_OFF);
      matrixState = false;
    }
    return;
  }
  unsigned long interval = (level == 2) ? 167 : 250; // 3/s DANGER, 2/s WARNING
  if (millis() - lastMatrixToggle >= interval) {
    lastMatrixToggle = millis();
    matrixState = !matrixState;
    matrix.loadFrame(matrixState ? MATRIX_ALL_ON : MATRIX_ALL_OFF);
  }
}

void handleWebClients() {
  WiFiClient client = server.available();
  if (!client) return;

  unsigned long start = millis();
  String req = "";
  while (client.connected() && millis() - start < 250) {
    if (client.available()) {
      char c = client.read();
      if (req.length() < 120) req += c;
      if (c == '\n') break;
    }
  }
  while (client.available()) client.read(); // flush rest of headers

  if (req.indexOf("GET /data") >= 0) {
    String statusStr = (currentLevel == 2) ? "DANGER" : (currentLevel == 1) ? "WARNING" : "NORMAL";
    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: application/json");
    client.println("Cache-Control: no-cache");
    client.println("Connection: close");
    client.println();
    client.print("{\"gas\":"); client.print(latestGas, 0);
    client.print(",\"hr\":"); client.print(bpm);
    client.print(",\"tilt\":"); client.print(latestTilt, 0);
    client.print(",\"tiltOK\":"); client.print(latestTiltOK ? "true" : "false");
    client.print(",\"temp\":"); client.print(latestTemp, 1);
    client.print(",\"bmeOK\":"); client.print(bmeOK ? "true" : "false");
    client.print(",\"maxOK\":"); client.print(maxOK ? "true" : "false");
    client.print(",\"mpuOK\":"); client.print(mpuOK ? "true" : "false");
    client.print(",\"buzzer\":"); client.print(latestBuzzer ? "true" : "false");
    client.print(",\"motor\":"); client.print(latestMotor ? "true" : "false");
    client.print(",\"tiltSec\":"); client.print(isTiltedOver89 ? (tiltElapsed / 1000) : 0);
    client.print(",\"status\":\""); client.print(statusStr);
    client.print("\",\"reason\":\""); client.print(latestReason);
    client.println("\"}");
  } else {
    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: text/html");
    client.println("Connection: close");
    client.println();
    client.print(INDEX_HTML);
  }
  client.stop();
}

void setup() {
  // Keep buzzer silent immediately on boot & warmup
  digitalWrite(BUZZER_PIN, BUZZER_OFF);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, BUZZER_OFF);

  pinMode(LED_PIN, OUTPUT);
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  digitalWrite(MOTOR_PIN, LOW);

  matrix.begin();
  matrix.loadFrame(MATRIX_ALL_OFF);

  Serial.begin(115200);
  delay(2000);
  Wire.begin();

  tft.init(240, 240);
  tft.setRotation(0);   // try 1, 2 or 3 if the text is sideways
  tft.fillScreen(ST77XX_BLACK);
  showLine(0, 5, 3, ST77XX_WHITE, "Starting...");

  bmeOK = bme.begin(0x76) || bme.begin(0x77);
  maxOK = pulse.begin(Wire);
  if (maxOK) pulse.setup();

  Wire.beginTransmission(MPU_ADDR);
  mpuOK = Wire.endTransmission() == 0;
  if (mpuOK) {
    Wire.beginTransmission(MPU_ADDR);
    Wire.write(0x6B);
    Wire.write(0);
    Wire.endTransmission();
  }

  Serial.println(bmeOK ? "BME280 OK" : "BME280 NOT FOUND");
  Serial.println(maxOK ? "MAX30102 OK" : "MAX30102 NOT FOUND");
  Serial.println(mpuOK ? "MPU6050 OK" : "MPU6050 NOT FOUND");

// Connect to WiFi
  Serial.print("Connecting to WiFi: ");
  Serial.println(WIFI_SSID);
  tft.fillScreen(ST77XX_BLACK);
  for (int i = 0; i < 8; i++) shown[i] = "";
  showLine(0, 5, 2, ST77XX_YELLOW, "Connecting to WiFi");
  showLine(1, 40, 2, ST77XX_WHITE, WIFI_SSID);

  WiFi.begin(WIFI_SSID, WIFI_PASS);
  unsigned long wifiStart = millis();
  int dots = 0;
  while ((WiFi.status() != WL_CONNECTED || WiFi.localIP() == IPAddress(0, 0, 0, 0)) && millis() - wifiStart < 20000) {
    delay(500);
    Serial.print(".");
    dots = dots % 10 + 1;
    String bar = "";
    for (int i = 0; i < dots; i++) bar += ".";
    showLine(2, 80, 3, ST77XX_CYAN, bar);
  }

  String ipText = "Offline";
  if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) {
    IPAddress ip = WiFi.localIP();
    ipText = String(ip[0]) + "." + ip[1] + "." + ip[2] + "." + ip[3];
    Serial.println("\nWiFi connected!");
    Serial.print("Open this URL in browser: http://");
    Serial.println(ip);
    server.begin();
    showLine(2, 80, 2, ST77XX_GREEN, "Connected!");
    showLine(3, 110, 2, ST77XX_CYAN, ipText);
  } else {
    Serial.println("\nWiFi failed or no IP assigned. Continuing offline.");
    showLine(2, 80, 2, ST77XX_RED, "WiFi failed");
    showLine(3, 110, 2, ST77XX_WHITE, "Continuing offline");
  }
  delay(3000);

  // Calibration with countdown
  Serial.println("Calibrating... Keep in clean air and hold upright.");
  tft.fillScreen(ST77XX_BLACK);
  for (int i = 0; i < 8; i++) shown[i] = "";
  showLine(0, 5, 2, ST77XX_YELLOW, "Calibrating...");
  showLine(1, 40, 2, ST77XX_WHITE, "Hold upright");
  showLine(3, 180, 2, ST77XX_CYAN, ipText);

  for (int sec = 60; sec > 0; sec--) {
    Serial.print("Calibrating... ");
    Serial.print(sec);
    Serial.println(" s left");
    showLine(2, 90, 6, ST77XX_WHITE, String(sec) + " s");
    delay(1000);
  }
  cleanRs = gasRs();
  if (mpuOK) readAccel(refX, refY, refZ);

  tft.fillScreen(ST77XX_BLACK);
  for (int i = 0; i < 8; i++) shown[i] = "";
}

void loop() {
  updateMatrixFlash(currentLevel);
  handleWebClients();

  bool finger = false;
  if (maxOK) {
    long ir = pulse.getIR();
    finger = ir > 50000;
    if (finger && checkForBeat(ir)) {
      unsigned long now = millis();
      int newBpm = 60000 / (now - lastBeat);
      lastBeat = now;
      if (newBpm > 40 && newBpm < 200) bpm = bpm ? (bpm * 3 + newBpm) / 4 : newBpm;
    }
    if (!finger) bpm = 0;
  }

  if (millis() - lastPrint < 1000) return;
  lastPrint = millis();

  float gas = 400 * pow(gasRs() / cleanRs, -2.769);

  float tilt = 0, x, y, z;
  bool tiltOK = mpuOK && readAccel(x, y, z);
  if (tiltOK) {
    float size = sqrt(x*x + y*y + z*z) * sqrt(refX*refX + refY*refY + refZ*refZ);
    if (size > 0) tilt = acos(constrain((x*refX + y*refY + z*refZ) / size, -1.0, 1.0)) * 180 / PI;
  }

  bool tiltDanger = false;
  if (tiltOK && tilt > TILT_DANGER) {
    if (!isTiltedOver89) {
      isTiltedOver89 = true;
      tiltDangerStart = millis();
    }
    tiltElapsed = millis() - tiltDangerStart;
    if (tiltElapsed >= TILT_DANGER_TIME) tiltDanger = true;
  } else {
    isTiltedOver89 = false;
    tiltDangerStart = 0;
    tiltElapsed = 0;
  }

  float temp = bmeOK ? bme.readTemperature() : 0;

  String reason = "";
  auto addReason = [&](String r) {
    if (reason.length() > 0) reason += " | ";
    reason += r;
  };

  int level = 0;
  if (gas >= GAS_DANGER)      { level = 2; addReason("Gas DANGER"); }
  else if (gas >= GAS_WARN)   { if (level < 1) level = 1; addReason("Gas WARN"); }

  if (bpm >= HR_DANGER)       { level = 2; addReason("HR DANGER"); }
  else if (bpm >= HR_WARN)    { if (level < 1) level = 1; addReason("HR WARN"); }

  if (tiltDanger)             { level = 2; addReason("Tilt >89° 30s DANGER"); }
  else if (tiltOK && tilt > TILT_DANGER) {
    if (level < 1) level = 1;
    addReason("Tilt >89° WARN (" + String(tiltElapsed / 1000) + "/30s)");
  }
  else if (tiltOK && tilt >= TILT_WARN) { if (level < 1) level = 1; addReason("Tilt WARN"); }

  if (bmeOK && temp >= TEMP_DANGER)    { level = 2; addReason("Temp DANGER"); }
  else if (bmeOK && temp >= TEMP_WARN) { if (level < 1) level = 1; addReason("Temp WARN"); }

  if (reason.length() == 0) reason = "All OK";

  latestGas = gas;
  latestTilt = tilt;
  latestTiltOK = tiltOK;
  latestTemp = temp;
  latestReason = reason;
  currentLevel = level;
  latestBuzzer = (level == 2);
  latestMotor = (level >= 1);

  digitalWrite(LED_PIN, level >= 1 ? HIGH : LOW);
  digitalWrite(BUZZER_PIN, latestBuzzer ? BUZZER_ON : BUZZER_OFF);
  digitalWrite(MOTOR_PIN, latestMotor ? HIGH : LOW);
  updateDisplay();
  updateTelegram(level, reason);

  Serial.print("Gas : "); Serial.print(gas, 0); Serial.print(" ppm | Heart Rate : ");
  if (bpm) Serial.print(bpm); else Serial.print("--");
  Serial.print(" bpm | Tilt : ");
  if (tiltOK) Serial.print(tilt, 0); else Serial.print("--");
  Serial.print("° | Temp : ");
  if (bmeOK) Serial.print(temp, 1); else Serial.print("--");
  Serial.println(" °C");

  Serial.print("Buzzer : "); Serial.print(latestBuzzer ? "ON" : "OFF");
  Serial.print(" | Vibration : "); Serial.println(latestMotor ? "ON" : "OFF");

  Serial.print("Status : ");
  Serial.print(level == 2 ? "DANGER" : level == 1 ? "WARNING" : "NORMAL");
  if (!bmeOK || !maxOK || !mpuOK) Serial.print(" (sensor missing)");
  Serial.println();

  Serial.print("Reason : ");
  Serial.println(reason);
  Serial.println();
}
