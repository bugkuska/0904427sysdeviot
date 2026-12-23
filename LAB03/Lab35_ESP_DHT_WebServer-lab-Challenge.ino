#include <WiFi.h>
#include <WebServer.h>
#include <DHT.h>

// ==================================================
// กำหนดค่าการเชื่อมต่อ Wi-Fi
// ==================================================
const char* ssid = "@MSU-IoT";
const char* password = "YOUR_PSK";

// กำหนดหมายเลขกลุ่มและรายชื่อสมาชิก (แก้ไขตามข้อมูลจริง)
const char* groupNumber = "01";
struct Member {
  const char* name;
  const char* id;
};
const Member members[] = {
  {"Student Name 1", "6700000001"},
  {"Student Name 2", "6700000002"},
  {"Student Name 3", "6700000003"},
  {"Student Name 4", "6700000004"}
};
const int memberCount = sizeof(members) / sizeof(members[0]);

// ==================================================
// กำหนดขา GPIO และชนิดของเซนเซอร์
// ==================================================
#define WIFI_LED 2
#define DHTPIN 4
#define DHTTYPE DHT22

// สร้างออบเจ็กต์ DHT22 และ Web Server
DHT dht(DHTPIN, DHTTYPE);
WebServer server(80);

// ตัวแปรเก็บสถานะ Web Server
bool serverRunning = false;

// ตัวแปรเก็บข้อมูลจากเซนเซอร์
float temperature = NAN;
float humidity = NAN;

// กำหนดช่วงเวลาอ่านข้อมูลทุก 3 วินาที
unsigned long previousMillis = 0;
const unsigned long sensorInterval = 3000;

// กำหนดเกณฑ์การแจ้งเตือนอุณหภูมิ
const float TEMP_THRESHOLD = 30.0;

// ==================================================
// ฟังก์ชันอ่านข้อมูลจาก DHT22
// ==================================================
void readSensor() {

  unsigned long currentMillis = millis();

  // ตรวจสอบว่าครบเวลาอ่านข้อมูลแล้วหรือไม่
  if (currentMillis - previousMillis >= sensorInterval) {

    previousMillis = currentMillis;

    // อ่านข้อมูลจากเซนเซอร์
    temperature = dht.readTemperature();
    humidity = dht.readHumidity();

    // ตรวจสอบความถูกต้องของข้อมูล
    if (isnan(temperature) || isnan(humidity)) {

      Serial.println("Sensor Error!");

    } else {

      Serial.print("Temperature: ");
      Serial.print(temperature, 1);
      Serial.print(" C | Humidity: ");
      Serial.print(humidity, 1);
      Serial.println(" %RH");

      // ตรวจสอบเงื่อนไขอุณหภูมิ
      if (temperature >= TEMP_THRESHOLD) {
        Serial.println("High Temperature Warning!");
      } else {
        Serial.println("Normal Temperature");
      }
    }
  }
}

// ==================================================
// ฟังก์ชันส่งข้อมูลเซนเซอร์ในรูปแบบ JSON
// ==================================================
// แปลงข้อความให้ปลอดภัยสำหรับใช้เป็น JSON string
String jsonEscape(const String& value) {
  String result;
  for (unsigned int i = 0; i < value.length(); i++) {
    unsigned char c = value[i];
    if (c == '"' || c == '\\') {
      result += '\\';
      result += (char)c;
    } else if (c < 32) {
      char encoded[7];
      snprintf(encoded, sizeof(encoded), "\\u%04x", (unsigned int)c);
      result += encoded;
    } else {
      result += (char)c;
    }
  }
  return result;
}

void handleData() {

  String json = "{";

  // ตรวจสอบความถูกต้องของข้อมูลเซนเซอร์
  if (isnan(temperature) || isnan(humidity)) {

    json += "\"temperature\":null,";
    json += "\"humidity\":null,";
    json += "\"error\":true,";

  } else {

    json += "\"temperature\":";
    json += String(temperature, 1);
    json += ",";

    json += "\"humidity\":";
    json += String(humidity, 1);
    json += ",";

    json += "\"error\":false,";
  }

  // ส่งค่าเกณฑ์อุณหภูมิไปยังหน้าเว็บ
  json += "\"threshold\":";
  json += String(TEMP_THRESHOLD, 1);

  // ส่งข้อมูลเครือข่ายจริงเพื่ออัปเดต Dashboard พร้อมข้อมูลเซนเซอร์
  json += ",\"ssid\":\"";
  json += jsonEscape(WiFi.SSID());
  json += "\",\"mac\":\"";
  json += jsonEscape(WiFi.macAddress());
  json += "\",\"ip\":\"";
  json += WiFi.localIP().toString();
  json += "\",\"rssi\":";
  json += String(WiFi.RSSI());

  json += "}";

  // ป้องกัน Browser ใช้ข้อมูลเดิมจาก Cache
  server.sendHeader("Cache-Control", "no-store");

  // ส่งข้อมูลกลับในรูปแบบ JSON
  server.send(200, "application/json", json);
}

// ==================================================
// สร้างหน้าเว็บด้วย HTML, CSS และ JavaScript
// ==================================================
const char webpage[] PROGMEM = R"rawliteral(

<!DOCTYPE html>
<html lang="th">

<head>

<meta charset="UTF-8">

<meta name="viewport"
      content="width=device-width, initial-scale=1.0">

<title>Smart Warehouse Monitoring</title>

<!-- ==============================================
     CSS: กำหนดรูปแบบการแสดงผลหน้าเว็บ
     ============================================== -->

<style>

* {
  box-sizing: border-box;
}

body {
  font-family: Arial, sans-serif;
  background: #f5f6f8;
  color: #171717;
  margin: 0;
  padding: 20px;
}

.container {
  max-width: 850px;
  margin: auto;
  background: white;
  border: 1px solid #dddddd;
  border-radius: 18px;
  padding: 24px;
}

h1 {
  font-size: 25px;
  margin-top: 0;
  margin-bottom: 25px;
}

h3 {
  font-size: 17px;
}

.wifi {
  color: #087443;
  font-size: 16px;
  margin-bottom: 22px;
}

/* ตารางข้อมูลสมาชิกและข้อมูลอุปกรณ์ */
.group-table { width: 100%; border-collapse: collapse; font-size: 14px; }
.group-table th, .group-table td { border: 1px solid #dddddd; padding: 9px; text-align: left; }
.group-table th { background: #f2f4f7; }
.table-wrap { overflow-x: auto; }
.network { font-size: 15px; line-height: 1.8; overflow-wrap: anywhere; }

.cards {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 14px;
}

.card {
  background: #f8f8f8;
  border: 1px solid #dddddd;
  border-radius: 12px;
  padding: 20px;
}

.card-title {
  color: #666666;
  font-size: 16px;
  margin-bottom: 20px;
}

.value {
  font-size: 28px;
  font-weight: bold;
}

.status {
  font-size: 18px;
  font-weight: bold;
  margin-top: 22px;
}

.normal {
  color: #087443;
}

.warning {
  color: #d62828;
}

.error {
  color: #d97706;
}

.info {
  font-size: 14px;
  color: #666666;
  margin-top: 20px;
}

hr {
  border: 0;
  border-top: 1px solid #dddddd;
  margin: 28px 0;
}

.slider-group {
  margin-top: 22px;
}

.slider-label {
  display: flex;
  justify-content: space-between;
  margin-bottom: 12px;
}

input[type="range"] {
  width: 100%;
  accent-color: #2878c8;
  cursor: pointer;
}

.checkbox-group {
  margin-top: 25px;
  margin-bottom: 20px;
}

button {
  width: 100%;
  border: 1px solid #cccccc;
  border-radius: 25px;
  background: white;
  padding: 12px;
  cursor: pointer;
  font-size: 15px;
}

button:hover {
  background: #eeeeee;
}

.mode {
  display: inline-block;
  font-size: 13px;
  background: #e8f1fc;
  color: #245a91;
  padding: 6px 12px;
  border-radius: 20px;
  margin-bottom: 15px;
}

@media (max-width: 480px) {

  body {
    padding: 10px;
  }

  .container {
    padding: 16px;
  }

  .cards {
    grid-template-columns: 1fr;
  }

}

</style>

</head>

<body>

<!-- ==============================================
     HTML: โครงสร้างหน้าเว็บ
     ============================================== -->

<div class="container">

  <h1>Smart Warehouse Monitoring</h1>

  <!-- แสดงสถานะการเชื่อมต่อ Wi-Fi -->
  <div class="wifi" id="wifiStatus">
    Connecting to ESP32...
  </div>

  <!-- ข้อมูลสมาชิก: ESP32 สร้างตารางจากอาร์เรย์ก่อนส่ง HTML -->
  <h3>Group Information</h3>
  %%GROUP_INFO%%
  <hr>
  <h3>Environmental Monitoring</h3>

  <!-- แสดงโหมดการทำงาน -->
  <div class="mode" id="mode">
    Real Sensor Mode
  </div>

  <!-- กล่องแสดงข้อมูลเซนเซอร์ -->
  <div class="cards">

    <div class="card">

      <div class="card-title">
        &#127777; Temperature
      </div>

      <div class="value" id="temperature">
        -- &deg;C
      </div>

    </div>

    <div class="card">

      <div class="card-title">
        &#128167; Humidity
      </div>

      <div class="value" id="humidity">
        -- %RH
      </div>

    </div>

  </div>

  <!-- แสดงสถานะอุณหภูมิ -->
  <div id="status" class="status">
    Waiting for sensor data...
  </div>

  <div class="info">
    Auto Refresh: 3 seconds
  </div>

  <hr>

  <h3>Device Information</h3>
  <div class="network">
    Wi-Fi (SSID): <span id="netSsid">--</span><br>
    MAC Address: <span id="netMac">--</span><br>
    IP Address: <span id="netIp">--</span><br>
    RSSI: <span id="netRssi">--</span>
  </div>
  <hr>

  <!-- ส่วนสำหรับจำลองข้อมูลเซนเซอร์ -->
  <h3>ทดลองเปลี่ยนค่าเซ็นเซอร์จำลอง</h3>

  <!-- Slider สำหรับจำลองอุณหภูมิ -->
  <div class="slider-group">

    <div class="slider-label">

      <span>Temperature</span>

      <strong id="tempLabel">
        28.5 &deg;C
      </strong>

    </div>

    <input type="range"
           id="tempSlider"
           min="15"
           max="50"
           step="0.1"
           value="28.5"
           oninput="simulateSensor()">

  </div>

  <!-- Slider สำหรับจำลองความชื้น -->
  <div class="slider-group">

    <div class="slider-label">

      <span>Humidity</span>

      <strong id="humLabel">
        65.0 %RH
      </strong>

    </div>

    <input type="range"
           id="humSlider"
           min="0"
           max="100"
           step="0.1"
           value="65"
           oninput="simulateSensor()">

  </div>

  <!-- จำลองกรณีเซนเซอร์อ่านข้อมูลไม่ได้ -->
  <div class="checkbox-group">

    <label>

      <input type="checkbox"
             id="sensorError"
             onchange="simulateSensor()">

      จำลองกรณีเซนเซอร์ทำงานผิดพลาด

    </label>

  </div>

  <!-- ปุ่มยกเลิกการจำลองและกลับไปอ่านค่าจริง -->
  <button onclick="resetSensor()">
    &#8634; คืนค่าเริ่มต้น
  </button>

</div>

<!-- ==============================================
     JavaScript: ควบคุมการทำงานของหน้าเว็บ
     ============================================== -->

<script>

// ตัวแปรกำหนดโหมดการจำลองข้อมูล
let simulationMode = false;

// ตัวแปรเก็บเกณฑ์การแจ้งเตือน
let threshold = 30.0;

// ป้องกันการร้องขอข้อมูลซ้อนกัน
let requestInProgress = false;

// ==================================================
// ฟังก์ชันแสดงข้อมูลบนหน้าเว็บ
// ==================================================
function updateDisplay(temp, hum, error) {

  const tempElement =
    document.getElementById("temperature");

  const humElement =
    document.getElementById("humidity");

  const statusElement =
    document.getElementById("status");

  // ตรวจสอบกรณีเซนเซอร์ทำงานผิดพลาด
  if (error || temp === null || hum === null) {

    tempElement.innerHTML = "-- &deg;C";

    humElement.innerHTML = "-- %RH";

    tempElement.style.color = "#666666";

    statusElement.innerHTML = "&#9888; Sensor Error!";

    statusElement.className = "status error";

    return;
  }

  // แสดงข้อมูลทศนิยม 1 ตำแหน่ง
  tempElement.innerHTML =
    Number(temp).toFixed(1) + " &deg;C";

  humElement.innerHTML =
    Number(hum).toFixed(1) + " %RH";

  // ตรวจสอบเงื่อนไขอุณหภูมิ
  if (temp >= threshold) {

    tempElement.style.color = "#d62828";

    statusElement.innerHTML =
      "&#9888; High Temperature Warning!";

    statusElement.className = "status warning";

  } else {

    tempElement.style.color = "#171717";

    statusElement.innerHTML =
      "&#10003; Normal Temperature";

    statusElement.className = "status normal";
  }
}

// ==================================================
// ฟังก์ชันร้องขอข้อมูลจริงจาก ESP32
// ==================================================
async function loadSensorData() {

  // ไม่ร้องขอข้อมูลซ้อนกัน
  if (requestInProgress) {
    return;
  }

  requestInProgress = true;

  try {

    // ส่ง HTTP GET Request ไปยัง /api/data
    const response = await fetch("/api/data", {
      cache: "no-store"
    });

    // ตรวจสอบ HTTP Status
    if (!response.ok) {
      throw new Error("HTTP Error");
    }

    // แปลงข้อมูล JSON เป็น JavaScript Object
    const data = await response.json();

    // อ่านเกณฑ์อุณหภูมิจาก ESP32
    threshold = data.threshold;

    // แสดงสถานะการติดต่อกับ ESP32
    document.getElementById("wifiStatus").textContent =
      "✓ " + data.ssid + " Connected";

    // ใช้ textContent เพื่อแสดงข้อมูลจริงจาก API โดยไม่ตีความเป็น HTML
    document.getElementById("netSsid").textContent = data.ssid;
    document.getElementById("netMac").textContent = data.mac;
    document.getElementById("netIp").textContent = data.ip;
    document.getElementById("netRssi").textContent = data.rssi + " dBm";

    document.getElementById("wifiStatus").style.color =
      "#087443";

    // แสดงข้อมูลจริงเฉพาะเมื่อไม่ได้จำลอง
    if (!simulationMode) {

      updateDisplay(
        data.temperature,
        data.humidity,
        data.error
      );

    }

  } catch (error) {

    // แสดงข้อความเมื่อไม่สามารถติดต่อ ESP32
    document.getElementById("wifiStatus").innerHTML =
      "&#9888; ESP32 Connection Lost";

    document.getElementById("wifiStatus").style.color =
      "#d62828";

    // ไม่แสดงข้อมูลเครือข่ายเก่าเมื่อไม่สามารถติดต่อ ESP32
    for (const id of ["netSsid", "netMac", "netIp", "netRssi"]) {
      document.getElementById(id).textContent = "--";
    }

    if (!simulationMode) {

      document.getElementById("temperature").innerHTML =
        "-- &deg;C";

      document.getElementById("humidity").innerHTML =
        "-- %RH";

      document.getElementById("status").innerHTML =
        "Connection Error!";

      document.getElementById("status").className =
        "status error";

    }

  } finally {

    requestInProgress = false;

  }
}

// ==================================================
// ฟังก์ชันจำลองข้อมูลเซนเซอร์
// ==================================================
function simulateSensor() {

  // เปิดโหมดจำลองเมื่อผู้ใช้ปรับ Slider
  simulationMode = true;

  document.getElementById("mode").innerHTML =
    "Simulation Mode";

  // อ่านค่าจาก Slider
  const temp = parseFloat(
    document.getElementById("tempSlider").value
  );

  const hum = parseFloat(
    document.getElementById("humSlider").value
  );

  // อ่านสถานะ Checkbox
  const error =
    document.getElementById("sensorError").checked;

  // แสดงค่าของ Slider
  document.getElementById("tempLabel").innerHTML =
    temp.toFixed(1) + " &deg;C";

  document.getElementById("humLabel").innerHTML =
    hum.toFixed(1) + " %RH";

  // นำค่าจำลองไปแสดงบนหน้าเว็บ
  updateDisplay(temp, hum, error);
}

// ==================================================
// ฟังก์ชันคืนค่าเริ่มต้น
// ==================================================
function resetSensor() {

  // ปิดโหมดจำลอง
  simulationMode = false;

  // คืนค่า Slider เป็นค่าเริ่มต้น
  document.getElementById("tempSlider").value = 28.5;

  document.getElementById("humSlider").value = 65;

  document.getElementById("sensorError").checked =
    false;

  document.getElementById("tempLabel").innerHTML =
    "28.5 &deg;C";

  document.getElementById("humLabel").innerHTML =
    "65.0 %RH";

  // กลับเข้าสู่โหมดอ่านข้อมูลจริง
  document.getElementById("mode").innerHTML =
    "Real Sensor Mode";

  // ร้องขอข้อมูลจริงจาก ESP32
  loadSensorData();
}

// เรียกข้อมูลเมื่อเปิดหน้าเว็บครั้งแรก
loadSensorData();

// ร้องขอข้อมูลจาก ESP32 ทุก 3 วินาที
setInterval(loadSensorData, 3000);

</script>

</body>

</html>

)rawliteral";

// ==================================================
// ฟังก์ชันส่งหน้าเว็บไปยัง Web Browser
// ==================================================
// ป้องกันอักขระพิเศษในชื่อสมาชิกทำให้ HTML ผิดรูปแบบ
String htmlEscape(const String& value) {
  String result = value;
  result.replace("&", "&amp;");
  result.replace("<", "&lt;");
  result.replace(">", "&gt;");
  result.replace("\"", "&quot;");
  result.replace("'", "&#39;");
  return result;
}

// สร้างตารางสมาชิกจากข้อมูลกลุ่มในส่วนต้นของโปรแกรม
String buildGroupInfo() {
  String html = "<p>Group No.: ";
  html += htmlEscape(groupNumber);
  html += " | Total Members: ";
  html += String(memberCount);
  html += "</p><div class='table-wrap'><table class='group-table'>";
  html += "<thead><tr><th>No.</th><th>Student Name</th><th>Student ID</th></tr></thead><tbody>";
  for (int i = 0; i < memberCount; i++) {
    html += "<tr><td>";
    html += String(i + 1);
    html += "</td><td>";
    html += htmlEscape(members[i].name);
    html += "</td><td>";
    html += htmlEscape(members[i].id);
    html += "</td></tr>";
  }
  html += "</tbody></table></div>";
  return html;
}

void handleRoot() {
  // นำตารางสมาชิกไปแทนตำแหน่งที่กำหนดใน HTML ต้นฉบับ
  String html = webpage;
  html.replace("%%GROUP_INFO%%", buildGroupInfo());
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/html; charset=UTF-8", html);
}

// ==================================================
// ฟังก์ชันตรวจสอบ Wi-Fi และควบคุม Web Server
// ==================================================
void updateWiFiStatus() {

  if (WiFi.status() == WL_CONNECTED) {

    // เปิด LED เมื่อเชื่อมต่อ Wi-Fi สำเร็จ
    digitalWrite(WIFI_LED, HIGH);

    // เริ่ม Web Server หากยังไม่ได้ทำงาน
    if (!serverRunning) {

      server.begin();
      serverRunning = true;

      Serial.println("\nWi-Fi Connected!");

      // แสดงข้อมูลสมาชิกกลุ่มเพื่อใช้ตรวจสอบใน Serial Monitor
      Serial.print("Group No.: ");
      Serial.println(groupNumber);
      Serial.print("Total Members: ");
      Serial.println(memberCount);
      for (int i = 0; i < memberCount; i++) {
        Serial.print(i + 1);
        Serial.print(". ");
        Serial.print(members[i].name);
        Serial.print(" - ");
        Serial.println(members[i].id);
      }

      Serial.print("SSID: ");
      Serial.println(WiFi.SSID());

      Serial.print("MAC Address: ");
      Serial.println(WiFi.macAddress());

      Serial.print("IP Address: ");
      Serial.println(WiFi.localIP());

      Serial.print("RSSI: ");
      Serial.print(WiFi.RSSI());
      Serial.println(" dBm");

      Serial.println("Web Server Started!");

      Serial.print("Open Browser: http://");
      Serial.println(WiFi.localIP());
    }

  } else {

    // ปิด LED เมื่อ Wi-Fi ขาดการเชื่อมต่อ
    digitalWrite(WIFI_LED, LOW);

    // หยุด Web Server
    if (serverRunning) {

      server.stop();
      serverRunning = false;

      Serial.println("Wi-Fi Disconnected!");
      Serial.println("Web Server Stopped!");
    }
  }
}

// ==================================================
// ฟังก์ชัน setup()
// ==================================================
void setup() {

  Serial.begin(115200);

  // กำหนดขา LED เป็นเอาต์พุต
  pinMode(WIFI_LED, OUTPUT);
  digitalWrite(WIFI_LED, LOW);

  // เริ่มต้นการทำงานของ DHT22
  dht.begin();

  // บันทึกเวลาเริ่มต้น
  previousMillis = millis();

  // กำหนดโหมดการทำงานของ Wi-Fi
  WiFi.mode(WIFI_STA);

  // เปิดการเชื่อมต่อใหม่โดยอัตโนมัติ
  WiFi.setAutoReconnect(true);

  // เริ่มต้นเชื่อมต่อ Wi-Fi
  WiFi.begin(ssid, password);

  Serial.print("Connecting to ");
  Serial.println(ssid);

  int attempts = 0;

  // รอเชื่อมต่อ Wi-Fi สูงสุดประมาณ 20 วินาที
  while (WiFi.status() != WL_CONNECTED
         && attempts < 40) {

    delay(500);
    Serial.print(".");
    attempts++;
  }

  // กำหนดเส้นทางสำหรับเรียกหน้าเว็บ
  server.on("/", HTTP_GET, handleRoot);

  // กำหนดเส้นทางสำหรับร้องขอข้อมูล JSON
  server.on("/api/data", HTTP_GET, handleData);

  // ตรวจสอบสถานะการเชื่อมต่อ
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("\nConnection Failed!");
  }

  // เริ่ม Web Server เมื่อ Wi-Fi พร้อมใช้งาน
  updateWiFiStatus();
}

// ==================================================
// ฟังก์ชัน loop()
// ==================================================
void loop() {

  // อ่านข้อมูล DHT22 ทุก 3 วินาที
  readSensor();

  // ตรวจสอบสถานะ Wi-Fi และ Web Server
  updateWiFiStatus();

  // ประมวลผล HTTP Request จาก Browser
  if (serverRunning) {
    server.handleClient();
  }

  delay(2);
}
