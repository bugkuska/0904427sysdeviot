#include <WiFi.h>       // ไลบรารีสำหรับเชื่อมต่อ Wi-Fi
#include <WebServer.h>  // ไลบรารีสำหรับสร้าง HTTP Web Server

// ==================================================
// 1. กำหนดค่าเครือข่ายและข้อมูลกลุ่ม
// ==================================================
const char* ssid = "@MSU-IoT";
const char* password = "YOUR_PSK";  // เปลี่ยนเป็นรหัสผ่านจริงก่อน Upload

const char* groupNumber = "01";

// โครงสร้างข้อมูลสมาชิก 1 คน
struct Member {
  const char* name;
  const char* id;
};

// ข้อมูลสมมติสำหรับทดสอบ: แก้ไขให้ตรงกับกลุ่มจริง
// หากมี 3 คน ให้ลบรายการของสมาชิกคนที่ 4 ออก
const Member members[] = {
  {"Student Name 1", "6700000001"},
  {"Student Name 2", "6700000002"},
  {"Student Name 3", "6700000003"},
  {"Student Name 4", "6700000004"}
};

// คำนวณจำนวนสมาชิกจากขนาดอาร์เรย์โดยอัตโนมัติ
const size_t memberCount = sizeof(members) / sizeof(members[0]);

// กำหนดขา LED แสดงสถานะ Wi-Fi และ Web Server
const int WIFI_LED = 2;
WebServer server(80);
bool serverRunning = false;

// ==================================================
// 2. แปลงอักขระพิเศษก่อนนำข้อมูลไปแสดงใน HTML
// ==================================================
String escapeHTML(String value) {
  value.replace("&", "&amp;");
  value.replace("<", "&lt;");
  value.replace(">", "&gt;");
  value.replace("\"", "&quot;");
  value.replace("'", "&#39;");
  return value;
}

// ==================================================
// 3. สร้างหน้าเว็บ My IoT Device เมื่อได้รับ HTTP GET /
// ==================================================
void handleRoot() {
  String html = "<!DOCTYPE html>";
  html.reserve(3000);  // จองพื้นที่สำหรับข้อความ HTML
  html += "<html lang='en'>";
  html += "<head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>My IoT Device</title>";

  // กำหนดรูปแบบหน้าเว็บด้วย CSS
  html += "<style>";
  html += "body {font-family: Arial, sans-serif; margin: 20px; color: #111111; background-color: #ffffff;}";
  html += "h1 {font-size: 28px;}";
  html += "h2 {font-size: 20px;}";
  html += "p {font-size: 18px;}";
  html += "hr {border: 0; border-top: 1px solid #cccccc; margin: 24px 0;}";
  html += "table {width: 100%; border-collapse: collapse; font-size: 16px;}";
  html += "th, td {border: 1px solid #cccccc; padding: 10px; text-align: left;}";
  html += "th {background-color: #f2f2f2;}";
  html += ".table-wrap {overflow-x: auto;}";
  html += "</style></head><body>";

  // ชื่อระบบ
  html += "<h1>My IoT Device</h1>";

  // ส่วนที่ 1: ข้อมูลกลุ่มและสมาชิก
  html += "<h2>Group Information</h2>";
  html += "<p>Group No.: ";
  html += escapeHTML(groupNumber);
  html += "</p>";
  html += "<p>Total Members: ";
  html += String(memberCount);
  html += "</p>";

  // สร้างตารางรายชื่อสมาชิก
  html += "<div class='table-wrap'><table>";
  html += "<thead><tr><th scope='col'>No.</th>";
  html += "<th scope='col'>Student Name</th>";
  html += "<th scope='col'>Student ID</th></tr></thead><tbody>";

  // วนซ้ำเพื่อแสดงสมาชิกทุกคนในอาร์เรย์
  for (size_t i = 0; i < memberCount; i++) {
    html += "<tr><td>";
    html += String(i + 1);
    html += "</td><td>";
    html += escapeHTML(members[i].name);
    html += "</td><td>";
    html += escapeHTML(members[i].id);
    html += "</td></tr>";
  }
  html += "</tbody></table></div>";
  html += "<hr>";

  // ส่วนที่ 2: ข้อมูลอุปกรณ์ อ่านค่าจริงจาก ESP32
  html += "<h2>Device Information</h2>";
  html += "<p>Wi-Fi: ";
  html += escapeHTML(WiFi.SSID());
  html += "</p>";
  html += "<p>MAC Address: ";
  html += WiFi.macAddress();
  html += "</p>";
  html += "<p>IP Address: ";
  html += WiFi.localIP().toString();
  html += "</p>";
  html += "<p>RSSI: ";
  html += String(WiFi.RSSI());
  html += " dBm</p>";
  html += "</body></html>";

  // ส่ง HTTP Response รหัส 200 (OK) และเอกสาร HTML
  server.send(200, "text/html; charset=UTF-8", html);
}

// ==================================================
// 4. ตรวจสอบ Wi-Fi และควบคุม Web Server
// ==================================================
void updateWiFiStatus() {
  if (WiFi.status() == WL_CONNECTED) {
    digitalWrite(WIFI_LED, HIGH);

    // เริ่ม Web Server เพียงครั้งเดียวต่อการเชื่อมต่อ
    if (!serverRunning) {
      server.begin();
      serverRunning = true;
      Serial.println("\nWi-Fi Connected!");

      // แสดงข้อมูลกลุ่มและสมาชิกใน Serial Monitor
      Serial.print("Group No.: ");
      Serial.println(groupNumber);
      Serial.print("Total Members: ");
      Serial.println(memberCount);
      for (size_t i = 0; i < memberCount; i++) {
        Serial.print(i + 1);
        Serial.print(". ");
        Serial.print(members[i].name);
        Serial.print(" - ");
        Serial.println(members[i].id);
      }

      // แสดงข้อมูลเครือข่ายหลังเชื่อมต่อสำเร็จ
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
    // เมื่อ Wi-Fi หลุด ให้ดับ LED และหยุด Web Server
    digitalWrite(WIFI_LED, LOW);
    if (serverRunning) {
      server.stop();
      serverRunning = false;
      Serial.println("Wi-Fi Disconnected!");
      Serial.println("Web Server Stopped!");
    }
  }
}

// ==================================================
// 5. setup() ทำงานครั้งเดียวเมื่อเริ่มต้น
// ==================================================
void setup() {
  Serial.begin(115200);
  pinMode(WIFI_LED, OUTPUT);
  digitalWrite(WIFI_LED, LOW);

  // ESP32 ทำงานแบบ Station และเปิด Auto Reconnect
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid, password);

  Serial.print("Connecting to ");
  Serial.println(ssid);

  // รอการเชื่อมต่อครั้งแรกสูงสุดประมาณ 20 วินาที
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 40) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  // กำหนด Route หลักสำหรับ HTTP GET
  server.on("/", HTTP_GET, handleRoot);

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("\nConnection Failed!");
  }
  updateWiFiStatus();
}

// ==================================================
// 6. loop() ทำงานซ้ำอย่างต่อเนื่อง
// ==================================================
void loop() {
  updateWiFiStatus();
  if (serverRunning) {
    server.handleClient();  // ประมวลผล HTTP Request จาก Browser
  }
  delay(2);
}
