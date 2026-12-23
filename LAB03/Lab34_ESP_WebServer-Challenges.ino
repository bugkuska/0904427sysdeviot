#include <WiFi.h>       // ไลบรารีสำหรับเชื่อมต่อ Wi-Fi
#include <WebServer.h>  // ไลบรารีสำหรับสร้าง Web Server

// กำหนดชื่อเครือข่าย Wi-Fi และรหัสผ่าน
const char* ssid = "@MSU-IoT";
const char* password = "YOUR_PSK";

// กำหนดข้อมูลนิสิต
const char* studentName = "Student Name";
const char* studentID = "6700000000";

// กำหนดขา GPIO 2 สำหรับ LED แสดงสถานะ Wi-Fi
const int WIFI_LED = 2;

// สร้าง Web Server ที่พอร์ต 80
WebServer server(80);

// เก็บสถานะการทำงานของ Web Server
bool serverRunning = false;

// ==================================================
// ฟังก์ชันสำหรับสร้างหน้าเว็บ
// ==================================================
void handleRoot() {

  // เริ่มต้นสร้างเอกสาร HTML
  String html = "<!DOCTYPE html>";
  html += "<html lang='en'>";
  html += "<head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' ";
  html += "content='width=device-width, initial-scale=1.0'>";
  html += "<title>My IoT Device</title>";

  // กำหนดรูปแบบการแสดงผลด้วย CSS
  html += "<style>";
  html += "body {";
  html += "font-family: Arial, sans-serif;";
  html += "margin: 20px;";
  html += "color: #111111;";
  html += "background-color: #ffffff;";
  html += "}";
  html += "h1 {font-size: 28px;}";
  html += "h2 {font-size: 20px;}";
  html += "p {font-size: 18px;}";
  html += "hr {border: 0; border-top: 1px solid #cccccc;}";
  html += "</style>";

  html += "</head>";
  html += "<body>";

  // แสดงหัวข้อหลักของหน้าเว็บ
  html += "<h1>My IoT Device</h1>";

  // ================================================
  // ส่วนที่ 1: ข้อมูลนิสิต (Student Information)
  // ================================================
  html += "<h2>Student Information</h2>";

  // แสดงชื่อและนามสกุลนิสิต
  html += "<p>Name: ";
  html += studentName;
  html += "</p>";

  // แสดงรหัสนิสิต
  html += "<p>Student ID: ";
  html += studentID;
  html += "</p>";

  // สร้างเส้นคั่นระหว่างข้อมูลทั้งสองส่วน
  html += "<hr>";

  // ================================================
  // ส่วนที่ 2: ข้อมูลอุปกรณ์ (Device Information)
  // ================================================
  html += "<h2>Device Information</h2>";

  // แสดงชื่อเครือข่าย Wi-Fi
  html += "<p>Wi-Fi: ";
  html += WiFi.SSID();
  html += "</p>";

  // แสดง MAC Address ของ ESP32
  html += "<p>MAC Address: ";
  html += WiFi.macAddress();
  html += "</p>";

  // แสดง IP Address ของ ESP32
  html += "<p>IP Address: ";
  html += WiFi.localIP().toString();
  html += "</p>";

  // แสดงระดับความแรงของสัญญาณ Wi-Fi
  html += "<p>RSSI: ";
  html += String(WiFi.RSSI());
  html += " dBm</p>";

  // ปิดเอกสาร HTML
  html += "</body>";
  html += "</html>";

  // ส่งเอกสาร HTML กลับไปยัง Web Browser
  // HTTP Status Code 200 หมายถึง OK
  server.send(200, "text/html; charset=UTF-8", html);
}

// ==================================================
// ฟังก์ชันตรวจสอบ Wi-Fi และควบคุม Web Server
// ==================================================
void updateWiFiStatus() {

  // ตรวจสอบสถานะการเชื่อมต่อ Wi-Fi
  if (WiFi.status() == WL_CONNECTED) {

    // เปิด LED เมื่อเชื่อมต่อ Wi-Fi สำเร็จ
    digitalWrite(WIFI_LED, HIGH);

    // เริ่ม Web Server หากยังไม่ได้ทำงาน
    if (!serverRunning) {

      server.begin();
      serverRunning = true;

      Serial.println("\nWi-Fi Connected!");

      // แสดงข้อมูลนิสิต
      Serial.print("Name: ");
      Serial.println(studentName);

      Serial.print("Student ID: ");
      Serial.println(studentID);

      // แสดงข้อมูลการเชื่อมต่อเครือข่าย
      Serial.print("SSID: ");
      Serial.println(WiFi.SSID());

      Serial.print("MAC Address: ");
      Serial.println(WiFi.macAddress());

      Serial.print("IP Address: ");
      Serial.println(WiFi.localIP());

      Serial.print("RSSI: ");
      Serial.print(WiFi.RSSI());
      Serial.println(" dBm");

      // แสดงสถานะและ URL ของ Web Server
      Serial.println("Web Server Started!");
      Serial.print("Open Browser: http://");
      Serial.println(WiFi.localIP());
    }

  } else {

    // ปิด LED เมื่อไม่ได้เชื่อมต่อ Wi-Fi
    digitalWrite(WIFI_LED, LOW);

    // หยุด Web Server เมื่อการเชื่อมต่อขาดหาย
    if (serverRunning) {

      server.stop();
      serverRunning = false;

      Serial.println("Wi-Fi Disconnected!");
      Serial.println("Web Server Stopped!");
    }
  }
}

// ==================================================
// ฟังก์ชัน setup() ทำงานเพียงครั้งเดียว
// ==================================================
void setup() {

  // เริ่มต้นการสื่อสารผ่าน Serial Monitor
  Serial.begin(115200);

  // กำหนดขา LED เป็นเอาต์พุต
  pinMode(WIFI_LED, OUTPUT);
  digitalWrite(WIFI_LED, LOW);

  // กำหนดให้ ESP32 ทำงานในโหมด Station
  WiFi.mode(WIFI_STA);

  // เปิดใช้งานการเชื่อมต่อ Wi-Fi ใหม่โดยอัตโนมัติ
  WiFi.setAutoReconnect(true);

  // เริ่มต้นเชื่อมต่อ Wi-Fi
  WiFi.begin(ssid, password);

  Serial.print("Connecting to ");
  Serial.println(ssid);

  // กำหนดจำนวนครั้งในการตรวจสอบการเชื่อมต่อ
  int attempts = 0;

  // รอเชื่อมต่อ Wi-Fi สูงสุดประมาณ 20 วินาที
  while (WiFi.status() != WL_CONNECTED
         && attempts < 40) {

    delay(500);
    Serial.print(".");
    attempts++;
  }

  // กำหนดเส้นทาง URL หลักของ Web Server
  // เมื่อได้รับ HTTP GET Request ให้เรียก handleRoot()
  server.on("/", HTTP_GET, handleRoot);

  // แสดงข้อความหากเชื่อมต่อ Wi-Fi ไม่สำเร็จ
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("\nConnection Failed!");
  }

  // ตรวจสอบสถานะ Wi-Fi และเริ่ม Web Server
  updateWiFiStatus();
}

// ==================================================
// ฟังก์ชัน loop() ทำงานซ้ำอย่างต่อเนื่อง
// ==================================================
void loop() {

  // ตรวจสอบสถานะ Wi-Fi, LED และ Web Server
  updateWiFiStatus();

  // ประมวลผล HTTP Request จาก Web Browser
  if (serverRunning) {
    server.handleClient();
  }

  // หน่วงเวลาก่อนเริ่มทำงานรอบถัดไป
  delay(2);
}
