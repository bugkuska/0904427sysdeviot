#include <WiFi.h>       // เชื่อมต่อเครือข่าย Wi-Fi
#include <WebServer.h>  // HTTP Web Server ของ ESP32
#include <DHT.h>        // Adafruit DHT sensor library
#include <math.h>       // NAN, isnan(), isfinite()
#include <stdlib.h>     // strtof()

// ============================================================
// 1. ข้อมูลกลุ่ม เครือข่าย และ GPIO (แก้ไขก่อน Upload)
// ============================================================
const char* ssid = "@MSU-IoT";
const char* password = "YOUR_PSK";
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
const char* deviceNames[RELAY_COUNT] = {"Ventilation Fan", "Lighting", "Dehumidifier", "Alarm"};
const int RELAY_ON = LOW;    // Relay แบบ Active LOW
const int RELAY_OFF = HIGH;
const float FAN_THRESHOLD = 30.0;
const float ALARM_THRESHOLD = 35.0;
const unsigned long SENSOR_INTERVAL = 3000;

DHT dht(DHTPIN, DHT22);
WebServer server(80);

// ============================================================
// 2. ตัวแปรสถานะของระบบ (ESP32 เป็นแหล่งข้อมูลหลัก)
// ============================================================
bool relayStates[RELAY_COUNT] = {false, false, false, false};
bool automaticMode = false; // เริ่มต้น Manual Mode
bool serverRunning = false;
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
  if (!dataReady()) { // รอค่าจากเซนเซอร์ครั้งแรก
    setRelay(1, false);
    setRelay(4, false);
  } else if (sensorError()) { // เซนเซอร์ผิดพลาด: ปิดพัดลม เปิด Alarm ตามโจทย์
    setRelay(1, false);
    setRelay(4, true);
  } else {
    setRelay(1, activeTemp() >= FAN_THRESHOLD);
    setRelay(4, activeTemp() >= ALARM_THRESHOLD);
  }
  // Relay 2 และ 3 ควบคุมด้วยตนเองทั้งสองโหมด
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
  json += ",\"alarmThreshold\":"; json += String(ALARM_THRESHOLD, 1);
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
  if (automaticMode && (channel == 1 || channel == 4)) {
    server.send(409, "text/plain", "Channel is under automatic control"); return;
  }
  setRelay(channel, state == "on");
  sendState();
}

void handleMode() {
  if (!allowControl()) return;
  String mode = server.arg("mode");
  if (mode != "manual" && mode != "auto") { badRequest(); return; }
  // เมื่อกลับ Manual ให้คงสถานะ Relay ล่าสุดไว้จนผู้ใช้สั่งเปลี่ยน
  automaticMode = (mode == "auto");
  applyAutomaticControl();
  sendState();
}

void handleAllOff() {
  if (!allowControl()) return;
  automaticMode = false; // ออกจาก Auto เพื่อไม่ให้ Relay เปิดเองรอบถัดไป
  allOff();
  sendState();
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

// ============================================================
// 5. Dashboard (HTML + CSS + JavaScript) เก็บไว้ใน Flash
// ============================================================
const char webpage[] PROGMEM = R"WAREHOUSE(
<!DOCTYPE html>
<html lang="th">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Smart Warehouse</title>
<style>
/* CSS: จัดหน้าเว็บให้ใกล้เคียงภาพตัวอย่างและรองรับมือถือ */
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
<h2>Operation Mode</h2><div class="controls" style="max-width:370px"><button id="manual" data-action onclick="command('/api/mode',{mode:'manual'})">Manual Mode</button><button id="auto" data-action onclick="command('/api/mode',{mode:'auto'})">Automatic Mode</button></div>
<h2>Device Control</h2><div class="grid" id="devices"></div>
<button class="alloff" data-action onclick="command('/api/alloff')">⏻ All OFF</button>
<hr><h2>Network Information</h2>
<div class="grid net"><div><small>SSID</small><div id="ssid">--</div></div><div><small>IP Address</small><div id="ip">--</div></div><div><small>MAC Address</small><div id="mac">--</div></div><div><small>RSSI</small><div id="rssi">--</div></div></div>
<p class="muted" style="margin-top:16px;font-size:13px">Auto Refresh: 3 seconds</p>
<hr>
<section class="simulation"><h2>ส่วนจำลองสำหรับอาจารย์ทดสอบ</h2>
<label><input type="checkbox" id="simEnable" data-action onchange="toggleSimulation()"> เปิดโหมดจำลอง</label>
<p class="notice">คำเตือน: ใน Automatic Mode ค่าจำลองจะสั่ง Relay 1 และ 4 จริง ให้ทดลองกับ LED บนโมดูลหรือโหลด DC แรงดันต่ำเท่านั้น</p>
<div class="slider"><div class="row"><label for="tempSlider" class="muted">Temperature</label><strong id="tempLabel">28.5 °C</strong></div><input id="tempSlider" type="range" min="15" max="50" step="0.1" value="28.5" oninput="showSliderLabels()" onchange="sendSimulation()" disabled></div>
<div class="slider"><div class="row"><label for="humSlider" class="muted">Humidity</label><strong id="humLabel">65.0 %RH</strong></div><input id="humSlider" type="range" min="0" max="100" step="0.1" value="65" oninput="showSliderLabels()" onchange="sendSimulation()" disabled></div>
<label><input id="simError" type="checkbox" onchange="sendSimulation()" disabled> จำลอง Sensor Error</label>
<button class="reset" data-action onclick="command('/api/simulation',{enabled:'0'})">↺ คืนค่าเริ่มต้น (ใช้ DHT22 จริง)</button>
<p id="feedback" class="feedback" role="status"></p></section>
</main>
<script>
// JavaScript: รับ JSON และอัปเดตเฉพาะข้อมูล ไม่โหลดทั้งหน้า
const $ = id => document.getElementById(id);
const icons = ['fan','bulb','drop','bell'];
let connected = false, busy = false, lastState = null, requestVersion = 0;

function showSliderLabels(){
  $('tempLabel').textContent = Number($('tempSlider').value).toFixed(1)+' °C';
  $('humLabel').textContent = Number($('humSlider').value).toFixed(1)+' %RH';
}

function enableControls(){
  document.querySelectorAll('[data-action]').forEach(b=>b.disabled=!connected||busy);
  const sim = !!(lastState && lastState.simulation);
  $('simEnable').disabled = !connected || busy;
  ['tempSlider','humSlider','simError'].forEach(id=>$(id).disabled=!connected||busy||!sim);
}

function render(s){
  lastState=s; connected=true;
  $('wifi').className='wifi good'; $('wifiText').textContent=s.ssid+' Connected';
  $('group').textContent=s.group;
  $('members').replaceChildren();
  // ใช้ textContent เพื่อไม่ตีความชื่อสมาชิกเป็นโค้ด HTML
  s.members.forEach(m=>{const tr=document.createElement('tr'); [m.id,m.name].forEach(v=>{const td=document.createElement('td');td.textContent=v;tr.append(td)});$('members').append(tr)});
  const valid=s.ready&&!s.error;
  $('temperature').textContent=valid?Number(s.temperature).toFixed(1)+' °C':'-- °C';
  $('humidity').textContent=valid?Number(s.humidity).toFixed(1)+' %RH':'-- %RH';
  const critical=valid&&s.temperature>=s.alarmThreshold;
  const high=valid&&s.temperature>=s.fanThreshold;
  $('temperature').className='value'+(high?' bad':'');
  $('status').className='status '+(!s.ready?'muted':s.error?'warn':high?'bad':'good');
  $('status').textContent=!s.ready?'Waiting for sensor data...':s.error?'⚠ Sensor Error!':critical?'⚠ Critical Temperature!':high?'⚠ High Temperature Warning!':'✓ Normal Temperature';
  $('simActive').hidden=!s.simulation;
  $('manual').classList.toggle('selected',s.mode==='manual'); $('auto').classList.toggle('selected',s.mode==='auto');
  // สร้าง Card จากสถานะจริงที่ ESP32 ส่งมา ไม่เดาสถานะหลังคลิก
  $('devices').replaceChildren();
  s.devices.forEach((d,i)=>{
    const card=document.createElement('div');card.className='card';
    card.innerHTML=`<div class="row"><svg class="icon ${d.on?'activeIcon':'deviceIcon'}"><use href="#i-${icons[i]}"/></svg><small class="device-state ${d.on?'good':'muted'}">${d.on?'● ON':'○ OFF'}</small></div><div class="device-name"></div><small class="pin"></small>`;
    card.querySelector('.device-name').textContent=d.name;
    card.querySelector('.pin').textContent='Relay '+(i+1)+' · GPIO '+d.gpio;
    if(s.mode==='auto'&&(i===0||i===3)){
      const p=document.createElement('div');p.className='autoLabel';p.textContent='Automatic Control';card.append(p);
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
  $('temperature').className='value';
  $('simActive').hidden=true; enableControls();
}

// กำหนด Timeout เพื่อไม่ให้การร้องขอค้างเมื่อ ESP32 ออกจากเครือข่าย
async function request(path,options={}){
  const controller=new AbortController();const timer=setTimeout(()=>controller.abort(),4500);
  try{const res=await fetch(path,{...options,cache:'no-store',signal:controller.signal});
    if(!res.ok){const error=new Error(await res.text());error.http=true;throw error}return await res.json();
  }finally{clearTimeout(timer)}
}

let polling=false,dragging=false;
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
  try{const s=await request('/api/state');if(version===requestVersion&&!busy)render(s)}
  catch(e){if(version===requestVersion&&!busy)offline()}
  finally{polling=false}
}

// ส่ง HTTP POST สำหรับทุกคำสั่งที่เปลี่ยนสถานะอุปกรณ์
async function command(path,params={}){
  if(busy||!connected)return;
  busy=true;requestVersion++;enableControls();$('feedback').textContent='';
  try{const s=await request(path,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded','X-Lab-Request':'1'},body:new URLSearchParams(params)});render(s)}
  catch(e){$('feedback').textContent='Command error: '+e.message;if(!e.http)offline()}
  finally{busy=false;enableControls();loadState()}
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
  server.on("/api/alloff", HTTP_POST, handleAllOff);
  server.on("/api/simulation", HTTP_POST, handleSimulation);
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
      // Auto ยังควบคุม R1/R4 ด้วยข้อมูลจริง แต่ปิดอุปกรณ์ Manual
      setRelay(2, false); setRelay(3, false);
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
  pinMode(WIFI_LED, OUTPUT); digitalWrite(WIFI_LED, LOW);
  // สั่ง HIGH (OFF) ทันทีหลังตั้งขาเป็น OUTPUT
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
