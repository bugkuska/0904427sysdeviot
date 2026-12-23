#include <WiFi.h>       // เชื่อมต่อเครือข่าย Wi-Fi
#include <WebServer.h>  // HTTP Web Server ของ ESP32
#include <DHT.h>        // Adafruit DHT sensor library
#include <math.h>       // NAN, isnan(), isfinite()
#include <stdlib.h>     // strtof()

// ============================================================
// 1. ข้อมูลกลุ่ม เครือข่าย และ GPIO (แก้ไขก่อน Upload)
// ============================================================
const char* ssid = "579smf001";
const char* password = "0814111142";
const char* groupName = "Group 01";
const char* studentIDs[] = {"6700000001", "6700000002", "6700000003", "6700000004"};
const char* studentNames[] = {"Student Name 1", "Student Name 2", "Student Name 3", "Student Name 4"};
const int MEMBER_COUNT = sizeof(studentIDs) / sizeof(studentIDs[0]);
static_assert(sizeof(studentIDs)/sizeof(studentIDs[0]) ==
              sizeof(studentNames)/sizeof(studentNames[0]), "Member count mismatch");

const int WIFI_LED = 2;
const int DHTPIN = 4;
const int RELAY_COUNT = 4;
const int relayPins[RELAY_COUNT] = {26, 25, 33, 32};
const char* deviceNames[RELAY_COUNT] = {"Ventilation Fan", "Humidifier", "Lighting", "Alarm"};
const int RELAY_ON = HIGH;  // Active HIGH: GPIO HIGH = Relay ON
const int RELAY_OFF = LOW;  // Active HIGH: GPIO LOW = Relay OFF
// ค่าเริ่มต้นและช่วงกันการสลับ Relay ถี่ (Hysteresis)
const float DEFAULT_FAN_THRESHOLD = 30.0;
const float DEFAULT_HUM_THRESHOLD = 70.0;
const float TEMP_HYSTERESIS = 0.5; // °C
const float HUM_HYSTERESIS = 2.0;  // %RH
// Setpoint ปรับได้จากหน้าเว็บ เก็บใน RAM จนกว่าจะ Reset บอร์ด
float FAN_THRESHOLD = DEFAULT_FAN_THRESHOLD;
float HUM_THRESHOLD = DEFAULT_HUM_THRESHOLD;
const unsigned long AUTO_START_DELAY = 3000; // รอ 3 วินาทีหลังสลับเข้า Auto
const unsigned long SENSOR_INTERVAL = 3000;

DHT dht(DHTPIN, DHT11);
WebServer server(80);

// ============================================================
// 2. ตัวแปรสถานะของระบบ (ESP32 เป็นแหล่งข้อมูลหลัก)
// ============================================================
bool relayStates[RELAY_COUNT] = {false, false, false, false};
bool automaticMode = false; // เริ่มต้น Manual Mode
bool autoStarting = false; // ช่วงรอก่อนเริ่มควบคุมอัตโนมัติ
unsigned long autoStartedAt = 0;
bool serverRunning = false;
// Token สำหรับฟอร์ม All OFF ลดการส่งฟอร์มข้ามเว็บไซต์โดยไม่ตั้งใจ
// ไม่ใช่ระบบยืนยันตัวตน
char allOffToken[17] = {0};
bool sensorReady = false;
float temperature = NAN, humidity = NAN;
unsigned long lastSensorRead = 0;
unsigned long lastWiFiRetry = 0;
const unsigned long WIFI_RETRY_INTERVAL = 20000;

// ข้อมูลจำลองอยู่บน ESP32 จึงทดสอบตรรกะควบคุม Relay จริงได้
// เปิดใช้เฉพาะระหว่างทดสอบ และจะยกเลิกเมื่อ Wi-Fi หลุด
bool simulationMode = false;
bool simulatedError = false;
float simulatedTemp = 28.5, simulatedHum = 65.0;

// ============================================================
// 3. ควบคุม Relay และตรวจวัดข้อมูล
// ============================================================
void setRelay(int channel, bool on) {
  if (channel < 1 || channel > RELAY_COUNT) return;
  int i = channel - 1; // ช่อง 1-4 แปลงเป็น index 0-3
  digitalWrite(relayPins[i], on ? RELAY_ON : RELAY_OFF);
  // แสดงข้อความเฉพาะเมื่อสถานะเปลี่ยน
  if (relayStates[i] != on) {
    relayStates[i] = on;
    Serial.printf("Relay %d: %s\n", channel, on ? "ON" : "OFF");
  }
}

void allOff() {
  for (int i = 1; i <= RELAY_COUNT; i++) setRelay(i, false);
}

void readSensor() {
  unsigned long now = millis();
  // ใช้ผลต่างเวลาเพื่อรองรับ millis() ที่วนกลับเมื่อเกินช่วง unsigned long
  if (now - lastSensorRead < SENSOR_INTERVAL) return;
  lastSensorRead = now;
  temperature = dht.readTemperature();
  humidity = dht.readHumidity();
  sensorReady = true;
  if (!isfinite(temperature) || !isfinite(humidity)) {
    Serial.println("DHT22 Sensor Error!");
  } else {
    Serial.printf("DHT22: %.1f C | %.1f %%RH\n", temperature, humidity);
  }
}

// เลือกข้อมูลจริงหรือข้อมูลจำลองเพื่อใช้แสดงผลและควบคุมอัตโนมัติ
bool dataReady() { return simulationMode || sensorReady; }
float activeTemp() { return simulationMode ? simulatedTemp : temperature; }
float activeHum() { return simulationMode ? simulatedHum : humidity; }
bool sensorError() {
  if (simulationMode) return simulatedError;
  return sensorReady && (!isfinite(temperature) || !isfinite(humidity));
}

void applyAutomaticControl() {
  if (!automaticMode) return; // Manual Mode ไม่เปลี่ยน Relay เอง

  // หลังสลับเข้า Auto ให้ CH1 และ CH2 ปิดไว้ก่อน 3 วินาที
  // ใช้ millis() เพื่อไม่ขัดขวาง Web Server และการอ่านเซนเซอร์
  if (autoStarting) {
    if (millis() - autoStartedAt < AUTO_START_DELAY) return;
    autoStarting = false;
    Serial.println("[AUTO] Automatic control started");
  }

  // ถ้ายังไม่มีข้อมูล หรืออ่านเซนเซอร์ไม่ได้ ให้ปิดสองช่องอัตโนมัติ
  // ไม่เปลี่ยนสถานะ CH3 และ CH4 เพราะเป็นช่อง Manual เท่านั้น
  if (!dataReady() || sensorError()) {
    setRelay(1, false);
    setRelay(2, false);
    return;
  }

  // CH1: เปิดเมื่อค่าที่วัดได้ >= Setpoint; ปิดเมื่อ <= Setpoint - 0.5°C
  // ระหว่างสองเกณฑ์ให้คงสถานะเดิม เพื่อลดการเปิด/ปิดถี่
  const float t = activeTemp();
  if (t >= FAN_THRESHOLD) setRelay(1, true);
  else if (t <= FAN_THRESHOLD - TEMP_HYSTERESIS) setRelay(1, false);

  // CH2: เครื่องเพิ่มความชื้น เปิดเมื่อความชื้น <= Setpoint (อากาศแห้ง)
  // ปิดเมื่อ >= Setpoint + 2%RH; ระหว่างเกณฑ์ให้คงสถานะเดิม
  const float h = activeHum();
  if (h <= HUM_THRESHOLD) setRelay(2, true);
  else if (h >= HUM_THRESHOLD + HUM_HYSTERESIS) setRelay(2, false);
  // CH3 (Lighting) และ CH4 (Alarm) ควบคุมผ่านหน้าเว็บเท่านั้น
}

void resetSimulation() {
  simulationMode = false;
  simulatedError = false;
  simulatedTemp = 28.5;
  simulatedHum = 65.0;
}

// ============================================================
// 4. สร้าง JSON สำหรับส่งสถานะระบบไปยัง Web Browser
// ============================================================
// ป้องกันเครื่องหมายพิเศษในชื่อกลุ่ม ชื่อสมาชิก และ SSID ทำให้ JSON เสีย
String jsonQuote(const String& value) {
  String out = "\"";
  for (unsigned int i = 0; i < value.length(); i++) {
    unsigned char c = value[i];
    if (c == '"' || c == '\\') { out += '\\'; out += (char)c; }
    else if (c < 32) { char b[7]; snprintf(b, sizeof(b), "\\u%04x", (unsigned)c); out += b; }
    else out += (char)c;
  }
  out += '"';
  return out;
}

void sendState() {
  String json;
  json.reserve(1400);
  bool ready = dataReady(), error = sensorError();
  json = "{\"group\":"; json += jsonQuote(groupName);
  json += ",\"members\":[";
  for (int i = 0; i < MEMBER_COUNT; i++) {
    if (i) json += ',';
    json += "{\"id\":"; json += jsonQuote(studentIDs[i]);
    json += ",\"name\":"; json += jsonQuote(studentNames[i]); json += '}';
  }
  json += "],\"ready\":"; json += ready ? "true" : "false";
  json += ",\"error\":"; json += error ? "true" : "false";
  json += ",\"temperature\":";
  json += ready && !error ? String(activeTemp(), 1) : String("null");
  json += ",\"humidity\":";
  json += ready && !error ? String(activeHum(), 1) : String("null");
  json += ",\"fanThreshold\":"; json += String(FAN_THRESHOLD, 1);
  json += ",\"humidityThreshold\":"; json += String(HUM_THRESHOLD, 1);
  json += ",\"tempHysteresis\":"; json += String(TEMP_HYSTERESIS, 1);
  json += ",\"humHysteresis\":"; json += String(HUM_HYSTERESIS, 1);
  json += ",\"autoStarting\":"; json += autoStarting ? "true" : "false";
  json += ",\"mode\":"; json += automaticMode ? "\"auto\"" : "\"manual\"";
  json += ",\"devices\":[";
  for (int i = 0; i < RELAY_COUNT; i++) {
    if (i) json += ',';
    json += "{\"name\":"; json += jsonQuote(deviceNames[i]);
    json += ",\"gpio\":"; json += String(relayPins[i]);
    json += ",\"on\":"; json += relayStates[i] ? "true" : "false";
    json += '}';
  }
  json += "],\"ssid\":"; json += jsonQuote(WiFi.SSID());
  json += ",\"mac\":"; json += jsonQuote(WiFi.macAddress());
  json += ",\"ip\":"; json += jsonQuote(WiFi.localIP().toString());
  json += ",\"rssi\":"; json += String(WiFi.RSSI());
  json += ",\"allOffToken\":"; json += jsonQuote(allOffToken);
  json += ",\"simulation\":"; json += simulationMode ? "true" : "false";
  json += ",\"simTemp\":"; json += String(simulatedTemp, 1);
  json += ",\"simHum\":"; json += String(simulatedHum, 1);
  json += ",\"simError\":"; json += simulatedError ? "true" : "false";
  json += '}';
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json; charset=UTF-8", json);
}

// ตรวจสอบคำขอ POST มาจากหน้า Dashboard ที่ใช้ header เฉพาะ
// เป็นเพียงการลดการส่งฟอร์มข้ามเว็บไซต์โดยไม่ตั้งใจ ไม่ใช่ Authentication
bool allowControl() {
  if (WiFi.status() != WL_CONNECTED) {
    server.send(503, "text/plain", "Wi-Fi disconnected"); return false;
  }
  if (server.header("X-Lab-Request") != "1") {
    server.send(403, "text/plain", "Invalid request header"); return false;
  }
  return true;
}

void badRequest() { server.send(400, "text/plain", "Invalid parameters"); }

void handleRelay() {
  if (!allowControl()) return;
  String ch = server.arg("channel"), state = server.arg("state");
  if (ch.length() != 1 || ch[0] < '1' || ch[0] > '4' ||
      (state != "on" && state != "off")) { badRequest(); return; }
  int channel = ch.toInt();
  // ตรวจเงื่อนไขที่ ESP32 ด้วย ไม่พึ่งแค่การซ่อนปุ่มบนหน้าเว็บ
  if (automaticMode && (channel == 1 || channel == 2)) {
    server.send(409, "text/plain", "Channel is under automatic control"); return;
  }
  setRelay(channel, state == "on");
  sendState();
}

// ใช้ตรรกะเปลี่ยนโหมดเดียวกันทั้ง API และ HTML Form
void changeMode(const String& mode) {
  // ปิดทุกช่องเฉพาะตอนเปลี่ยนจาก Manual ไป Automatic จริง
  if (mode == "auto" && !automaticMode) {
    allOff();
    automaticMode = true;
    autoStarting = true;
    autoStartedAt = millis();
    Serial.println("[MODE] Automatic | All Relays OFF | Wait 3 seconds");
  } else if (mode == "manual") {
    // เมื่อกลับ Manual ให้คงสถานะล่าสุดไว้ และยกเลิกช่วงรอ Auto
    automaticMode = false;
    autoStarting = false;
    Serial.println("[MODE] Manual");
  }
}

// API เดิมสำหรับความเข้ากันได้กับ Dashboard รุ่นก่อน
void handleMode() {
  if (!allowControl()) return;
  String mode = server.arg("mode");
  if (mode != "manual" && mode != "auto") { badRequest(); return; }
  changeMode(mode);
  sendState();
}

// V5: เปลี่ยนโหมดผ่าน HTML Form POST โดยตรง ไม่ใช้ fetch()
// ตรวจ token แบบเดียวกับ All OFF ซึ่งผ่านการทดลองกับบอร์ดแล้ว
void handleModeForm() {
  if (WiFi.status() != WL_CONNECTED) {
    server.send(503, "text/plain", "Wi-Fi disconnected"); return;
  }
  if (server.arg("token") != allOffToken) {
    server.send(403, "text/plain", "Invalid mode form. Reload dashboard."); return;
  }
  String mode = server.arg("mode");
  if (mode != "manual" && mode != "auto") { badRequest(); return; }
  Serial.print("[HTTP] POST /set-mode: "); Serial.println(mode);
  changeMode(mode);
  // HTTP 303: กลับไปหน้าเว็บด้วย GET และอ่านสถานะจริงจาก ESP32
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Location", automaticMode ? "/?mode=auto#operationMode" : "/?mode=manual#operationMode");
  server.send(303, "text/plain", "Mode changed");
}

// ปิดทุกช่องด้วยสัญญาณ LOW และออกจาก Auto ก่อนเสมอ
void executeAllOff() {
  automaticMode = false;
  autoStarting = false; // ยกเลิกการรอเริ่ม Auto ด้วย
  allOff();
  Serial.println("[ALL OFF] Manual Mode | All GPIO LOW");
  for (int i = 0; i < RELAY_COUNT; i++) {
    Serial.printf("R%d GPIO %d: OFF (LOW)\n", i + 1, relayPins[i]);
  }
}

// API เดิมสำหรับหน้าเว็บรุ่นก่อนหน้า (POST + header)
void handleAllOff() {
  if (!allowControl()) return;
  if (server.arg("action") != "off") { badRequest(); return; }
  executeAllOff();
  sendState();
}

// ฟอร์ม HTML ส่ง POST โดยตรง ไม่ต้องรอ fetch หรือ polling
void handleAllOffForm() {
  if (WiFi.status() != WL_CONNECTED) {
    server.send(503, "text/plain", "Wi-Fi disconnected"); return;
  }
  if (server.arg("token") != allOffToken || server.arg("action") != "off") {
    server.send(403, "text/plain", "Invalid All OFF form. Reload dashboard."); return;
  }
  Serial.println("[HTTP] POST /all-off");
  executeAllOff();
  // HTTP 303 ให้ Browser กลับไปหน้า Dashboard ด้วย GET
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Location", "/?alloff=1");
  server.send(303, "text/plain", "All Relays OFF");
}

// อ่านและตรวจสอบค่าตัวเลขจำลองก่อนใช้งาน
bool parseNumber(const String& input, float minimum, float maximum, float& result) {
  if (input.length() == 0 || input.length() > 20) return false;
  char* end;
  const char* start = input.c_str();
  float value = strtof(start, &end);
  if (end == start || *end != '\0' || !isfinite(value) || value < minimum || value > maximum) return false;
  result = value;
  return true;
}

// V8: รับ Setpoint ผ่าน HTML Form POST เช่นเดียวกับปุ่ม All OFF
// ไม่ต้องใช้ fetch() ในการส่งคำสั่งนี้; ตรวจค่าทั้งคู่ก่อนเปลี่ยนจริง
void handleSetpointsForm() {
  if (WiFi.status() != WL_CONNECTED) {
    server.send(503, "text/plain", "Wi-Fi disconnected"); return;
  }
  if (server.arg("token") != allOffToken) {
    server.send(403, "text/plain", "Invalid setpoint form. Reload dashboard."); return;
  }
  if (!automaticMode) {
    server.send(409, "text/plain", "Select Automatic Mode first"); return;
  }
  String action = server.arg("action");
  float t, h;
  if (action == "reset") {
    t = DEFAULT_FAN_THRESHOLD; h = DEFAULT_HUM_THRESHOLD;
  } else if (action == "apply") {
    if (!parseNumber(server.arg("temperature"), 15, 45, t) ||
        !parseNumber(server.arg("humidity"), 20, 100 - HUM_HYSTERESIS, h)) { badRequest(); return; }
    // จำกัดเกณฑ์ความชื้นสูงสุด 98%RH เพื่อให้เกณฑ์ปิดไม่เกิน 100%RH
    // ตรงกับความละเอียด Slider: 0.5°C และ 1%RH
    t = roundf(t * 2.0f) / 2.0f;
    h = roundf(h);
  } else { badRequest(); return; }
  // อัปเดตเกณฑ์เท่านั้น ไม่เปลี่ยน Operation Mode หรือ Simulation Mode
  FAN_THRESHOLD = t;
  HUM_THRESHOLD = h;
  Serial.printf("[SETPOINT] Temperature %.1f C | Humidity %.1f %%RH\n", t, h);
  applyAutomaticControl(); // เคารพช่วงรอ 3 วินาที และไม่เปลี่ยน CH3/CH4
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Location", "/?setpoints=1#automaticSettings");
  server.send(303, "text/plain", "Setpoints saved");
}

void handleSimulation() {
  if (!allowControl()) return;
  String enabled = server.arg("enabled");
  if (enabled == "0") {
    resetSimulation(); // กลับไปใช้ DHT22 จริง
  } else if (enabled == "1") {
    float t, h;
    String e = server.arg("error");
    if (!parseNumber(server.arg("temperature"), 15, 50, t) ||
        !parseNumber(server.arg("humidity"), 0, 100, h) ||
        (e != "0" && e != "1")) { badRequest(); return; }
    simulationMode = true; simulatedTemp = t; simulatedHum = h; simulatedError = (e == "1");
  } else { badRequest(); return; }
  applyAutomaticControl();
  sendState();
}

// รับคำสั่งคืนค่าจำลองผ่าน HTML Form โดยไม่ใช้ fetch()
void handleResetSimulationForm() {
  if (WiFi.status() != WL_CONNECTED) {
    server.send(503, "text/plain", "Wi-Fi disconnected"); return;
  }
  // ตรวจ token เหมือนปุ่ม All OFF และเปลี่ยนโหมด
  if (server.arg("token") != allOffToken || server.arg("enabled") != "0") {
    server.send(403, "text/plain", "Invalid reset form. Reload dashboard."); return;
  }
  Serial.println("[HTTP] POST /reset-simulation");
  // ปิด Simulation Mode และคืนค่า Slider เป็น 28.5 / 65.0
  resetSimulation();
  // คง Manual/Auto เดิมไว้ หากอยู่ Auto ให้ใช้ข้อมูล DHT22 จริง
  applyAutomaticControl();
  Serial.println("[SIM] Reset complete | Real DHT22 mode");
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Location", "/?simreset=1#simulationSection");
  server.send(303, "text/plain", "Simulation reset");
}

// ============================================================
// 5. Dashboard (HTML + CSS + JavaScript) เก็บไว้ใน Flash
// ============================================================
const char webpage[] PROGMEM = R"WAREHOUSE(
<!DOCTYPE html>
<html lang="th">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Smart Warehouse V8</title>
<style>
/* CSS: จัดหน้าเว็บให้ใกล้เคียงภาพตัวอย่างและรองรับมือถือ */
.modeForm{flex:1;margin:0}.modeForm button{width:100%}
*{box-sizing:border-box}body{margin:0;padding:12px;background:#fafafa;color:#171717;font:15px/1.5 Arial,Tahoma,sans-serif}
main{max-width:900px;margin:auto;padding:20px;border:1px solid #dedede;border-radius:18px;background:#fff}
header,.row{display:flex;align-items:center;justify-content:space-between;gap:12px}h1{font-size:23px;margin:0}h2{font-size:17px;margin:22px 0 12px}p{margin:0}.muted,small{color:#666}small{font-size:13px}.wifi{margin:20px 0;color:#087443}.good{color:#087443}.bad{color:#c22c2c}.warn{color:#aa6200}.panel,.card{border:1px solid #ddd;border-radius:13px;padding:14px;background:#fafafa}.grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:13px}.label{color:#666;font-size:14px}.value{font-size:26px;font-weight:600;margin-top:14px}.status{font-weight:600;margin:18px 0}table{width:100%;border-collapse:collapse;margin-top:13px;table-layout:fixed}th,td{text-align:left;padding:9px 0;border-bottom:1px solid #e8e8e8;overflow-wrap:anywhere}th{font-weight:500}tr:last-child td{border:0}.group th:first-child{width:44%}.controls{display:flex;gap:8px;margin-top:12px}.controls button{flex:1}button{font:inherit;font-weight:600;border:1px solid #ddd;border-radius:22px;background:#fff;color:#444;padding:7px 13px;cursor:pointer}button.selected{background:#efefef;border-color:#efefef;color:#111}button.on.selected{background:#087443;color:#fff;border-color:#087443}button:disabled{opacity:.45;cursor:not-allowed}.autoLabel{text-align:center;background:#eee;border-radius:18px;padding:7px;font-size:13px;margin-top:12px}.device-name{font-weight:600;margin:14px 0 7px}.alloff{width:100%;color:#c22c2c;border-color:#d44;margin-top:16px}.net{row-gap:12px;overflow-wrap:anywhere}hr{border:0;border-top:1px solid #e1e1e1;margin:24px 0}.simulation{padding:4px 0}.slider{margin:16px 0}.slider input{width:100%;accent-color:#777;cursor:pointer;margin:12px 0 0}.reset{width:100%;margin-top:14px}.notice{font-size:13px;color:#996000;margin-top:8px}.feedback{min-height:20px;font-size:13px;color:#a12222;margin-top:9px}.icon{width:20px;height:20px;display:inline-block;vertical-align:middle;fill:none;stroke:currentColor;stroke-width:1.7;stroke-linecap:round;stroke-linejoin:round}.deviceIcon{color:#666}.activeIcon{color:#087443}.simActive{background:#fff8e8;border:1px solid #ebd7ad;padding:6px 10px;border-radius:8px;color:#865200;margin:10px 0}.simActive[hidden], [hidden]{display:none!important}
@media(max-width:520px){main{padding:13px}body{padding:7px}.grid{gap:8px}.card{padding:10px}.value{font-size:21px}.controls button{padding:7px 8px}.net{font-size:13px}}
</style>
</head>
<body>
<!-- HTML: ไอคอน SVG แบบออฟไลน์ ไม่ต้องเรียก CDN หรืออินเทอร์เน็ต -->
<svg width="0" height="0" style="position:absolute" aria-hidden="true"><defs>
<symbol id="i-warehouse" viewBox="0 0 24 24"><path d="M3 9l9-5 9 5v12H3zM7 21V12h10v9M7 16h10M7 19h10"/></symbol>
<symbol id="i-wifi" viewBox="0 0 24 24"><path d="M3 9a14 14 0 0 1 18 0M6 12a9 9 0 0 1 12 0M9 15a4 4 0 0 1 6 0M12 19h.01"/></symbol>
<symbol id="i-users" viewBox="0 0 24 24"><circle cx="9" cy="8" r="3"/><path d="M3 20v-2a6 6 0 0 1 12 0v2M16 5a3 3 0 0 1 0 6m2 3a5 5 0 0 1 3 5v1"/></symbol>
<symbol id="i-thermo" viewBox="0 0 24 24"><path d="M9 14V5a3 3 0 0 1 6 0v9a5 5 0 1 1-6 0zM12 9v8"/></symbol>
<symbol id="i-drop" viewBox="0 0 24 24"><path d="M12 3c2 4 7 8 7 12a7 7 0 0 1-14 0c0-4 5-8 7-12zM9 15a3 3 0 0 0 3 3"/></symbol>
<symbol id="i-fan" viewBox="0 0 24 24"><circle cx="12" cy="12" r="2"/><path d="M12 10c-5-5-1-8 2-7s3 5 0 8M14 12c5-5 8-1 7 2s-5 3-8 0M12 14c5 5 1 8-2 7s-3-5 0-8M10 12c-5 5-8 1-7-2s5-3 8 0"/></symbol>
<symbol id="i-bulb" viewBox="0 0 24 24"><path d="M9 18h6M10 21h4M8 15a7 7 0 1 1 8 0l-1 3H9z"/></symbol>
<symbol id="i-bell" viewBox="0 0 24 24"><path d="M4 17h16l-2-3V9a6 6 0 0 0-12 0v5zM10 21h4"/></symbol>
</defs></svg>
<main>
<header><div><h1>Smart Warehouse</h1><p class="muted">Monitoring and Control System</p></div><svg class="icon"><use href="#i-warehouse"/></svg></header>
<div class="wifi" id="wifi"><svg class="icon"><use href="#i-wifi"/></svg> <span id="wifiText">Connecting to ESP32...</span></div>
<section class="panel group"><div class="row"><strong><svg class="icon"><use href="#i-users"/></svg> Group Information</strong><strong id="group">--</strong></div>
<table><thead><tr><th>Student ID</th><th>Name</th></tr></thead><tbody id="members"></tbody></table></section>
<h2>Environmental Monitoring</h2>
<div class="grid"><div class="card"><div class="label"><svg class="icon"><use href="#i-thermo"/></svg> Temperature</div><div class="value" id="temperature">-- °C</div></div>
<div class="card"><div class="label"><svg class="icon" style="color:#3782a8"><use href="#i-drop"/></svg> Humidity</div><div class="value" id="humidity">-- %RH</div></div></div>
<div id="status" class="status muted" role="status">Waiting for sensor data...</div>
<div id="simActive" class="simActive" hidden>Simulation Mode — แสดงและใช้ค่าจำลองในการควบคุมอัตโนมัติ</div>
<hr>
<h2 id="operationMode">Operation Mode</h2>
<!-- V5: ใช้ฟอร์มแยกกันและ hidden input เพื่อให้ mode ถูกส่งแม้ปุ่มถูก disable ตอน submit -->
<div class="controls" style="max-width:370px">
<form method="POST" action="/set-mode" class="modeForm" id="manualForm">
<input type="hidden" name="token" id="manualToken">
<input type="hidden" name="mode" value="manual">
<button type="submit" id="manual" disabled>Manual Mode</button>
</form>
<form method="POST" action="/set-mode" class="modeForm" id="autoForm">
<input type="hidden" name="token" id="autoToken">
<input type="hidden" name="mode" value="auto">
<button type="submit" id="auto" disabled>Automatic Mode</button>
</form>
</div>
<p id="modeFeedback" class="feedback" role="status" aria-live="polite"></p>
<p class="notice" id="autoInfo" hidden></p>
<!-- V8: เกณฑ์ควบคุมแยกจาก Slider จำลองค่าเซนเซอร์ -->
<section class="panel" id="automaticSettings" style="margin-top:16px">
<h2 style="margin-top:0">Automatic Control Settings</h2>
<p class="muted" id="setpointSource">ปรับเกณฑ์เปรียบเทียบกับค่าที่วัดได้จาก DHT22</p>
<form method="POST" action="/setpoints" id="setpointForm">
<input type="hidden" name="token" id="setpointToken">
<input type="hidden" name="action" id="setpointAction" value="apply">
<!-- hidden input ยังส่งค่าได้แม้ Slider ถูก disable ระหว่างส่งฟอร์ม -->
<input type="hidden" name="temperature" id="setpointTempValue" value="30">
<input type="hidden" name="humidity" id="setpointHumValue" value="70">
<div class="slider"><div class="row"><label for="tempSetpoint" class="muted">Temperature Setpoint · CH1</label><strong id="tempSetLabel">30.0 °C</strong></div>
<input id="tempSetpoint" type="range" min="15" max="45" step="0.5" value="30" disabled>
<p class="muted" id="tempCompare">--</p></div>
<div class="slider"><div class="row"><label for="humSetpoint" class="muted">Humidity Setpoint · CH2 (Humidifier)</label><strong id="humSetLabel">70 %RH</strong></div>
<input id="humSetpoint" type="range" min="20" max="98" step="1" value="70" disabled>
<p class="muted" id="humCompare">--</p></div>
<p class="notice">เลื่อนแล้วปล่อยเพื่อบันทึกอัตโนมัติ · CH1 เปิดเมื่ออุณหภูมิสูงถึงเกณฑ์ ปิดเมื่อลดลง 0.5°C · CH2 เปิดเมื่อความชื้นต่ำถึงเกณฑ์ ปิดเมื่อเพิ่มขึ้น 2%RH</p>
<div class="controls"><button type="submit" id="applySetpoints" disabled>Apply Setpoints</button><button type="submit" id="resetSetpoints" disabled>คืนค่าเกณฑ์ 30°C / 70%RH</button></div>
</form><p id="setpointFeedback" class="feedback" role="status" aria-live="polite"></p>
</section>
<h2>Device Control</h2><div class="grid" id="devices"></div>
<!-- ฟอร์ม All OFF แยกจาก JavaScript command() -->
<form method="POST" action="/all-off" id="allOffForm">
<input type="hidden" name="token" id="allOffToken">
<input type="hidden" name="action" value="off">
<button type="submit" id="allOffButton" class="alloff" disabled><svg class="icon" viewBox="0 0 24 24" aria-hidden="true"><path d="M12 2v10M6 5a9 9 0 1 0 12 0"/></svg> All OFF</button>
</form>
<p id="feedback" class="feedback" role="status" aria-live="polite"></p>
<hr><h2>Network Information</h2>
<div class="grid net"><div><small>SSID</small><div id="ssid">--</div></div><div><small>IP Address</small><div id="ip">--</div></div><div><small>MAC Address</small><div id="mac">--</div></div><div><small>RSSI</small><div id="rssi">--</div></div></div>
<p class="muted" style="margin-top:16px;font-size:13px">Auto Refresh: 3 seconds · Active HIGH · v8</p>
<hr>
<section class="simulation" id="simulationSection"><h2>ส่วนจำลองสำหรับอาจารย์ทดสอบ</h2>
<label><input type="checkbox" id="simEnable" data-action onchange="toggleSimulation()"> เปิดโหมดจำลอง</label>
<p class="notice">คำเตือน: ใน Automatic Mode ค่าจำลองจะสั่ง Relay 1 และ 2 จริง ให้ทดลองกับ LED บนโมดูลหรือโหลด DC แรงดันต่ำเท่านั้น</p>
<div class="slider"><div class="row"><label for="tempSlider" class="muted">Temperature</label><strong id="tempLabel">28.5 °C</strong></div><input id="tempSlider" type="range" min="15" max="50" step="0.1" value="28.5" oninput="showSliderLabels()" onchange="sendSimulation()" disabled></div>
<div class="slider"><div class="row"><label for="humSlider" class="muted">Humidity</label><strong id="humLabel">65.0 %RH</strong></div><input id="humSlider" type="range" min="0" max="100" step="0.1" value="65" oninput="showSliderLabels()" onchange="sendSimulation()" disabled></div>
<label><input id="simError" type="checkbox" onchange="sendSimulation()" disabled> จำลอง Sensor Error</label>
<!-- ส่ง POST โดยตรงเหมือนปุ่ม All OFF; ไม่รอ fetch -->
<form method="POST" action="/reset-simulation" id="simResetForm">
<input type="hidden" name="token" id="simResetToken">
<input type="hidden" name="enabled" value="0">
<button type="submit" class="reset" id="simResetButton" disabled>↺ คืนค่าเริ่มต้น (ใช้ DHT22 จริง)</button>
</form>
<p id="simFeedback" class="feedback" role="status" aria-live="polite"></p>
</section>
</main>
<script>
// JavaScript: รับ JSON และอัปเดตเฉพาะข้อมูล ไม่โหลดทั้งหน้า
const $ = id => document.getElementById(id);
const icons = ['fan','drop','bulb','bell'];
let connected = false, busy = false, lastState = null, requestVersion = 0;
let allOffConfirmed = new URLSearchParams(window.location.search).get("alloff") === "1";
let modeConfirmed = new URLSearchParams(window.location.search).get("mode");
let simResetConfirmed = new URLSearchParams(window.location.search).get("simreset") === "1";
let setpointConfirmed = new URLSearchParams(window.location.search).get("setpoints") === "1";
let setpointDirty = false;

// แสดงเกณฑ์ที่เลือกและผลเปรียบเทียบจากข้อมูลล่าสุดของ ESP32
function showSetpointLabels(){
  const t=Number($('tempSetpoint').value), h=Number($('humSetpoint').value);
  $('tempSetLabel').textContent=t.toFixed(1)+' °C';
  $('humSetLabel').textContent=h.toFixed(0)+' %RH';
  const s=lastState;
  $('setpointSource').textContent=s&&s.simulation?'Simulation Mode: เปรียบเทียบกับค่าจำลอง (Relay ทำงานจริง)':'Real Sensor Mode: เปรียบเทียบกับค่าที่วัดจาก DHT22 จริง';
  // CH1 เปรียบเทียบแบบลดอุณหภูมิ; CH2 เปรียบเทียบแบบเพิ่มความชื้น
  const compare=(value,target,band,unit,increase=false)=>{
    if(!s||!connected||!s.ready||s.error||!Number.isFinite(value))return 'ไม่มีข้อมูลเซนเซอร์ที่ใช้เปรียบเทียบ';
    const offTarget=increase?target+band:target-band;
    const on=increase?value<=target:value>=target;
    const off=increase?value>=offTarget:value<=offTarget;
    const result=on?'ถึงเกณฑ์เปิด':off?'ถึงเกณฑ์ปิด':'อยู่ในช่วง Hysteresis (คงสถานะเดิม)';
    return value.toFixed(1)+' '+unit+' | ON '+(increase?'≤ ':'≥ ')+target.toFixed(1)+' | OFF '+(increase?'≥ ':'≤ ')+offTarget.toFixed(1)+' · '+result;
  };
  $('tempCompare').textContent=compare(s?.temperature,t,s?.tempHysteresis??0.5,'°C');
  $('humCompare').textContent=compare(s?.humidity,h,s?.humHysteresis??2,'%RH',true);
}

function showSliderLabels(){
  $('tempLabel').textContent = Number($('tempSlider').value).toFixed(1)+' °C';
  $('humLabel').textContent = Number($('humSlider').value).toFixed(1)+' %RH';
}

function enableControls(){
  document.querySelectorAll('[data-action]').forEach(b=>b.disabled=!connected||busy);
  // ปุ่ม All OFF ไม่ต้องรอ polling; ป้องกันเฉพาะคำสั่งควบคุมที่ยังไม่จบ
  $('allOffButton').disabled = !connected || busy || !$('allOffToken').value;
  // ฟอร์มเปลี่ยนโหมดใช้ token เดียวกับ All OFF
  ['manual','auto'].forEach(id=>$(id).disabled=!connected||busy||!$(id+'Token').value);
  $('simResetButton').disabled = !connected || busy || !$('simResetToken').value;
  ['tempSetpoint','humSetpoint','applySetpoints','resetSetpoints'].forEach(id=>$(id).disabled=!connected||busy||!$('setpointToken').value||lastState?.mode!=='auto');
  const sim = !!(lastState && lastState.simulation);
  $('simEnable').disabled = !connected || busy;
  ['tempSlider','humSlider','simError'].forEach(id=>$(id).disabled=!connected||busy||!sim);
}

function render(s){
  lastState=s; connected=true;
  $('allOffToken').value=s.allOffToken||'';
  $('manualToken').value=$('autoToken').value=s.allOffToken||'';
  $('simResetToken').value=s.allOffToken||'';
  $('setpointToken').value=s.allOffToken||'';
  // Polling ห้ามเขียนทับ Slider ระหว่างที่กำลังปรับค่า
  if(!setpointDirty){$('tempSetpoint').value=s.fanThreshold;$('humSetpoint').value=s.humidityThreshold;}
  showSetpointLabels();
  if(setpointConfirmed){
    setpointConfirmed=false;
    $('setpointFeedback').style.color='#087443';
    $('setpointFeedback').textContent='Setpoints saved: '+s.fanThreshold+' °C / '+s.humidityThreshold+' %RH';
    history.replaceState(null,'','/#automaticSettings');
  }
  // ยืนยันจากสถานะจริงของ ESP32 หลัง redirect
  if(simResetConfirmed){
    simResetConfirmed=false;
    const ok=!s.simulation&&!s.simError&&Number(s.simTemp)===28.5&&Number(s.simHum)===65;
    $('simFeedback').style.color=ok?'#087443':'#a12222';
    $('simFeedback').textContent=ok?'คืนค่าสำเร็จ — ใช้ข้อมูล DHT22 จริง':'Reset not confirmed: check Serial Monitor';
    history.replaceState(null,'','/#simulationSection');
  }
  // ยืนยันการเปลี่ยนโหมดจาก JSON จริงหลัง POST/303/GET
  if(modeConfirmed){
    const ok=s.mode===modeConfirmed;
    $('modeFeedback').style.color=ok?'#087443':'#a12222';
    $('modeFeedback').textContent=ok?(s.mode==='auto'?'Automatic Mode confirmed':'Manual Mode confirmed'):'Mode not confirmed: check Serial Monitor';
    modeConfirmed=null;
    history.replaceState(null,'','/#operationMode');
  }
  // แสดงผลยืนยันหลัง HTTP 303 โดยตรวจสถานะที่ ESP32 ส่งกลับจริง
  if(allOffConfirmed){
    allOffConfirmed=false;
    const ok=s.mode==='manual'&&s.devices.length===4&&s.devices.every(d=>!d.on);
    $('feedback').style.color=ok?'#087443':'#a12222';
    $('feedback').textContent=ok?'All Relays OFF - Manual Mode':'All OFF not confirmed: check Serial Monitor';
    history.replaceState(null,'','/');
  }
  $('wifi').className='wifi good'; $('wifiText').textContent=s.ssid+' Connected';
  $('group').textContent=s.group;
  $('members').replaceChildren();
  // ใช้ textContent เพื่อไม่ตีความชื่อสมาชิกเป็นโค้ด HTML
  s.members.forEach(m=>{const tr=document.createElement('tr'); [m.id,m.name].forEach(v=>{const td=document.createElement('td');td.textContent=v;tr.append(td)});$('members').append(tr)});
  const valid=s.ready&&!s.error;
  $('temperature').textContent=valid?Number(s.temperature).toFixed(1)+' °C':'-- °C';
  $('humidity').textContent=valid?Number(s.humidity).toFixed(1)+' %RH':'-- %RH';
  const high=valid&&s.temperature>=s.fanThreshold;
  const lowHum=valid&&s.humidity<=s.humidityThreshold;
  $('temperature').className='value'+(high?' bad':'');
  $('humidity').className='value'+(lowHum?' bad':'');
  // แยกสีข้อความอุณหภูมิและความชื้นออกจากกัน
  $('status').className='status';
  if(!s.ready){
    $('status').innerHTML='<span class="muted">Waiting for sensor data...</span>';
  }else if(s.error){
    $('status').innerHTML='<span class="warn">⚠ Sensor Error!</span>';
  }else{
    const tempStatus=high?'<span class="bad">⚠ High Temperature Warning!</span>':'<span class="good">✓ Normal Temperature</span>';
    const humStatus=lowHum?'<span class="bad">⚠ Low Humidity Warning!</span>':'<span class="good">✓ Normal Humidity</span>';
    $('status').innerHTML=tempStatus+' · '+humStatus;
  }
  $('simActive').hidden=!s.simulation;
  $('manual').classList.toggle('selected',s.mode==='manual'); $('auto').classList.toggle('selected',s.mode==='auto');
  $('autoInfo').hidden=s.mode!=='auto';
  $('autoInfo').textContent=s.autoStarting?'All Relays OFF — รอเริ่มควบคุมอัตโนมัติ 3 วินาที':'CH1: ≥ '+s.fanThreshold+' °C · CH2: ≤ '+s.humidityThreshold+' %RH · CH3/CH4: Manual';
  // สร้าง Card จากสถานะจริงที่ ESP32 ส่งมา ไม่เดาสถานะหลังคลิก
  $('devices').replaceChildren();
  s.devices.forEach((d,i)=>{
    const card=document.createElement('div');card.className='card';
    card.innerHTML=`<div class="row"><svg class="icon ${d.on?'activeIcon':'deviceIcon'}"><use href="#i-${icons[i]}"/></svg><small class="device-state ${d.on?'good':'muted'}">${d.on?'● ON':'○ OFF'}</small></div><div class="device-name"></div><small class="pin"></small>`;
    card.querySelector('.device-name').textContent=d.name;
    card.querySelector('.pin').textContent='Relay '+(i+1)+' · GPIO '+d.gpio;
    if(s.mode==='auto'&&(i===0||i===1)){
      const p=document.createElement('div');p.className='autoLabel';p.textContent=s.autoStarting?'Starting Auto…':i===0?'Auto · Temperature ≥ '+s.fanThreshold+' °C':'Auto · Humidity ≤ '+s.humidityThreshold+' %RH';card.append(p);
    }else{
      const controls=document.createElement('div');controls.className='controls';
      ['on','off'].forEach(v=>{const b=document.createElement('button');b.textContent=v.toUpperCase();b.dataset.action='';b.className=v+((d.on===(v==='on'))?' selected':'');b.onclick=()=>command('/api/relay',{channel:i+1,state:v});controls.append(b)});card.append(controls);
    }
    $('devices').append(card);
  });
  ['ssid','ip','mac'].forEach(k=>$(k).textContent=s[k]); $('rssi').textContent=s.rssi+' dBm';
  $('simEnable').checked=s.simulation;
  // อย่าทับค่าขณะผู้ใช้กำลังลาก Slider; onchange จะส่งค่าเมื่อปล่อย
  if (!dragging){$('tempSlider').value=s.simTemp;$('humSlider').value=s.simHum;$('simError').checked=s.simError;showSliderLabels()}
  enableControls();
}

function offline(){
  connected=false; $('wifi').className='wifi bad';$('wifiText').textContent='ESP32 Connection Lost';
  $('temperature').textContent='-- °C';$('humidity').textContent='-- %RH';
  $('status').className='status warn';$('status').textContent='Connection Error! Device status unavailable.';
  $('devices').querySelectorAll('.device-state').forEach(el=>{el.className='device-state muted';el.textContent='? UNKNOWN'});
  $('devices').querySelectorAll('.activeIcon').forEach(el=>el.classList.replace('activeIcon','deviceIcon'));
  $('devices').querySelectorAll('button.selected').forEach(el=>el.classList.remove('selected'));
  $('temperature').className='value'; $('humidity').className='value';
  $('autoInfo').hidden=true; $('simActive').hidden=true; showSetpointLabels(); enableControls();
}

// กำหนด Timeout เพื่อไม่ให้การร้องขอค้างเมื่อ ESP32 ออกจากเครือข่าย
async function request(path,options={}){
  const controller=new AbortController();const timer=setTimeout(()=>controller.abort(),4500);
  try{const res=await fetch(path,{...options,cache:'no-store',signal:controller.signal});
    if(!res.ok){const error=new Error(await res.text());error.http=true;throw error}return await res.json();
  }finally{clearTimeout(timer)}
}

let polling=false,dragging=false,pollPromise=null;
['tempSlider','humSlider'].forEach(id=>{
  $(id).addEventListener('pointerdown',()=>dragging=true);
  $(id).addEventListener('pointercancel',()=>dragging=false);
  $(id).addEventListener('keydown',()=>dragging=true);
  $(id).addEventListener('keyup',()=>dragging=false);
});
window.addEventListener('pointerup',()=>dragging=false);
async function loadState(){
  if(busy||polling||dragging)return;
  polling=true;const version=requestVersion;
  // เก็บ Promise เพื่อให้คำสั่งควบคุมรอ GET ที่กำลังทำงานอยู่ได้
  pollPromise=request('/api/state');
  try{const s=await pollPromise;if(version===requestVersion&&!busy)render(s)}
  catch(e){if(version===requestVersion&&!busy)offline()}
  finally{polling=false;pollPromise=null}
}

// ส่ง HTTP POST สำหรับทุกคำสั่งที่เปลี่ยนสถานะอุปกรณ์
async function command(path,params={}){
  if(busy||!connected)return;
  busy=true;requestVersion++;enableControls();
  const feedback=$('feedback');
  const isAllOff=path==='/api/alloff';
  feedback.style.color='#666';
  feedback.textContent=isAllOff?'Sending All OFF...':'';
  try{
    // รอ GET ที่ค้างอยู่ก่อนส่ง POST เพื่อไม่ให้คำขอชนกัน
    if(pollPromise){try{await pollPromise}catch(e){/* ส่งคำสั่งต่อเมื่อ GET สิ้นสุด */}}
    const s=await request(path,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded','X-Lab-Request':'1'},body:new URLSearchParams(params).toString()});
    render(s);
    // ยืนยันจากสถานะที่ ESP32 ส่งกลับ ไม่ใช่การเปลี่ยนสีปุ่มเอง
    if(isAllOff){
      if(s.mode!=='manual'||s.devices.length!==4||s.devices.some(d=>d.on)){
        throw new Error('ESP32 did not confirm all relays OFF');
      }
      feedback.style.color='#087443';
      feedback.textContent='All Relays OFF - Manual Mode';
    }
  }catch(e){
    feedback.style.color='#a12222';
    feedback.textContent='Command error: '+e.message;
    if(!e.http)offline();
  }finally{busy=false;enableControls();loadState()}
}
function toggleSimulation(){
  if(!$('simEnable').checked){command('/api/simulation',{enabled:'0'});return}
  if(!confirm('เปิดโหมดจำลอง? ใน Automatic Mode ระบบจะสั่ง Relay จริง ใช้เฉพาะโหลดแรงดันต่ำ')){$('simEnable').checked=false;return}
  sendSimulation();
}
function sendSimulation(){
  dragging=false;showSliderLabels();
  if(!$('simEnable').checked)return;
  command('/api/simulation',{enabled:'1',temperature:$('tempSlider').value,humidity:$('humSlider').value,error:$('simError').checked?'1':'0'});
}
// หยุด polling เมื่อส่งฟอร์มเพื่อไม่ให้เกิด GET ใหม่ระหว่างเปลี่ยนหน้า
$('allOffForm').addEventListener('submit',function(event){
  if(busy||!connected||!$('allOffToken').value){event.preventDefault();return;}
  busy=true;requestVersion++;enableControls();
  $('feedback').style.color='#666';$('feedback').textContent='Sending All OFF...';
});
// ฟอร์มเปลี่ยนโหมดไม่เรียก command() และไม่รอ GET ที่ค้างอยู่
// ข้อมูล mode และ token อยู่ใน hidden input ซึ่งไม่ถูก disable
['manual','auto'].forEach(id=>{
  $(id+'Form').addEventListener('submit',function(event){
    if(busy||!connected||!$(id+'Token').value){event.preventDefault();return;}
    busy=true;requestVersion++;enableControls();
    $('modeFeedback').style.color='#666';
    $('modeFeedback').textContent='Changing to '+(id==='auto'?'Automatic':'Manual')+' Mode...';
  });
});
// หยุด polling เมื่อส่งฟอร์มคืนค่า และคง hidden input ให้ส่งได้
$('simResetForm').addEventListener('submit',function(event){
  if(busy||!connected||!$('simResetToken').value){event.preventDefault();return;}
  busy=true;requestVersion++;enableControls();
  $('simFeedback').style.color='#666';
  $('simFeedback').textContent='Resetting simulation...';
});
// เมื่อปล่อย Slider ส่งฟอร์มทันที; ปุ่ม Apply เป็นทางเลือกสำรอง
['tempSetpoint','humSetpoint'].forEach(id=>{
  $(id).addEventListener('input',()=>{setpointDirty=true;showSetpointLabels();});
  $(id).addEventListener('change',()=>{
    if(!busy&&connected&&lastState?.mode==='auto')$('setpointForm').requestSubmit($('applySetpoints'));
  });
});
$('setpointForm').addEventListener('submit',function(event){
  if(busy||!connected||!$('setpointToken').value||lastState?.mode!=='auto'){event.preventDefault();return;}
  $('setpointAction').value=event.submitter===$('resetSetpoints')?'reset':'apply';
  $('setpointTempValue').value=$('tempSetpoint').value;
  $('setpointHumValue').value=$('humSetpoint').value;
  // hidden inputs ไม่ถูก disable จึงส่งค่าครบแม้ปิดปุ่มและ Slider
  busy=true;requestVersion++;enableControls();
  $('setpointFeedback').textContent='Saving setpoints...';
});
enableControls();loadState();setInterval(loadState,3000);
</script>
</body>
</html>
)WAREHOUSE";

// ============================================================
// 6. กำหนด HTTP Routes
// ============================================================
void setupRoutes() {
  // ให้ WebServer เก็บ header ที่ใช้ตรวจคำขอควบคุม
  const char* keys[] = {"X-Lab-Request"};
  server.collectHeaders(keys, 1);
  server.on("/", HTTP_GET, []() {
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "text/html; charset=UTF-8", webpage);
  });
  server.on("/api/state", HTTP_GET, sendState);
  server.on("/api/relay", HTTP_POST, handleRelay);
  server.on("/api/mode", HTTP_POST, handleMode);
  server.on("/set-mode", HTTP_POST, handleModeForm);
  server.on("/api/alloff", HTTP_POST, handleAllOff);
  server.on("/all-off", HTTP_POST, handleAllOffForm);
  server.on("/api/simulation", HTTP_POST, handleSimulation);
  server.on("/reset-simulation", HTTP_POST, handleResetSimulationForm);
  server.on("/setpoints", HTTP_POST, handleSetpointsForm);
  server.onNotFound([]() { server.send(404, "text/plain", "Page Not Found"); });
}

// ============================================================
// 7. จัดการ Wi-Fi, LED และ Web Server
// ============================================================
void updateWiFiStatus() {
  if (WiFi.status() == WL_CONNECTED) {
    digitalWrite(WIFI_LED, HIGH);
    if (!serverRunning) {
      server.begin(); serverRunning = true;
      Serial.println("\nWi-Fi Connected! Web Server Started!");
      Serial.print("SSID: "); Serial.println(WiFi.SSID());
      Serial.print("MAC Address: "); Serial.println(WiFi.macAddress());
      Serial.print("Open Browser: http://"); Serial.println(WiFi.localIP());
      Serial.printf("RSSI: %ld dBm\n", (long)WiFi.RSSI());
    }
  } else {
    digitalWrite(WIFI_LED, LOW);
    // ยกเลิกค่าจำลองเมื่อเครือข่ายขาดหาย เพื่อให้ Auto ใช้เซนเซอร์จริง
    if (simulationMode) resetSimulation();
    if (automaticMode) {
      // Auto ยังควบคุม CH1/CH2 ด้วยข้อมูลจริง แต่ปิด CH3/CH4
      setRelay(3, false); setRelay(4, false);
    } else {
      allOff();
    }
    if (serverRunning) {
      server.stop(); serverRunning = false;
      Serial.println("Wi-Fi Disconnected! Web Server Stopped!");
      lastWiFiRetry = millis();
    }
    // หาก Auto Reconnect ยังไม่สำเร็จ ให้ลองใหม่เป็นระยะโดยไม่รอแบบ blocking
    if (millis() - lastWiFiRetry >= WIFI_RETRY_INTERVAL) {
      lastWiFiRetry = millis();
      WiFi.reconnect();
    }
  }
}

// ============================================================
// 8. setup() และ loop()
// ============================================================
void setup() {
  Serial.begin(115200);
  Serial.println("Smart Warehouse v8 | Active HIGH | Cooling CH1 | Humidification CH2");
  // สร้าง token ใหม่ทุกครั้งที่เปิดเครื่อง (Arduino-ESP32 random)
  snprintf(allOffToken, sizeof(allOffToken), "%08lx%08lx",
           (unsigned long)random(0x7fffffffL),
           (unsigned long)random(0x7fffffffL));
  pinMode(WIFI_LED, OUTPUT); digitalWrite(WIFI_LED, LOW);
  // สั่ง LOW (OFF) ทันทีหลังตั้งขาเป็น OUTPUT
  // ไม่รับประกันว่าจะไม่เกิดพัลส์ระหว่าง Reset ก่อน setup() เริ่ม
  for (int i = 0; i < RELAY_COUNT; i++) {
    pinMode(relayPins[i], OUTPUT);
    digitalWrite(relayPins[i], RELAY_OFF);
  }
  allOff();
  dht.begin(); lastSensorRead = millis();
  setupRoutes();
  // ไม่ใช้ while รอ Wi-Fi: ให้ loop() ตรวจวัดข้อมูลได้แม้ไม่มีเครือข่าย
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  if (password[0] == '\0') WiFi.begin(ssid); // รองรับ Wi-Fi ไม่มีรหัสผ่าน
  else WiFi.begin(ssid, password);
  lastWiFiRetry = millis();
  Serial.print("Connecting to "); Serial.println(ssid);
}

void loop() {
  readSensor();          // อ่าน DHT22 จริงทุก 3 วินาทีในทุกโหมด
  updateWiFiStatus();    // ตรวจ Wi-Fi และจัดการการขาดการเชื่อมต่อ
  applyAutomaticControl(); // ตรรกะ Auto ทำบน ESP32 ไม่ขึ้นกับ Browser
  if (serverRunning) server.handleClient();
  delay(2);
}
