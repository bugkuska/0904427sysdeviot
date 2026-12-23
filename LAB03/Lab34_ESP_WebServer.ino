#include <WiFi.h>       // ไลบรารีสำหรับการเชื่อมต่อ Wi-Fi
#include <WebServer.h>  // ไลบรารีสำหรับสร้าง HTTP Web Server

// กำหนดชื่อเครือข่าย Wi-Fi และรหัสผ่าน
const char* ssid = "@MSU-IoT";
const char* password = "YOUR_PSK";

// กำหนดขา GPIO 2 สำหรับ LED แสดงสถานะ Wi-Fi
const int WIFI_LED = 2;

// สร้าง Web Server สำหรับ HTTP ที่พอร์ต 80
WebServer server(80);

// ตัวแปรสำหรับเก็บสถานะการทำงานของ Web Server
bool serverRunning = false;

// ==================================================
// ฟังก์ชันสร้างและส่งหน้าเว็บไปยัง Web Browser
// ==================================================
void handleRoot() {

  // สร้างเอกสาร HTML
  String html = "<!DOCTYPE html>";
  html += "<html lang='en'>";
  html += "<head>";
  html += "<meta charset='UTF-8'>";

  // กำหนดให้หน้าเว็บรองรับหน้าจอสมาร์ตโฟน
  html += "<meta name='viewport' ";
  html += "content='width=device-width, initial-scale=1.0'>";

  // กำหนดชื่อหน้าเว็บ
  html += "<title>ESP32 Web Server</title>";
  html += "</head>";
  html += "<body>";

  // แสดงหัวข้อของหน้าเว็บ
  html += "<h1>ESP32 Web Server</h1>";
  html += "<h2>Internet of Things Laboratory</h2>";
  html += "<hr>";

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
  html += "</body></html>";

  // ส่ง HTTP Response กลับไปยัง Web Browser
  // 200 หมายถึงการประมวลผลคำขอสำเร็จ
  // text/html หมายถึงข้อมูลที่ส่งกลับเป็นเอกสาร HTML
  server.send(200, "text/html; charset=UTF-8", html);
}

// ==================================================
// ฟังก์ชันตรวจสอบ Wi-Fi และควบคุม Web Server
// ==================================================
void updateWiFiStatus() {

  // ตรวจสอบว่า ESP32 เชื่อมต่อ Wi-Fi อยู่หรือไม่
  if (WiFi.status() == WL_CONNECTED) {

    // เปิด LED เมื่อเชื่อมต่อ Wi-Fi สำเร็จ
    digitalWrite(WIFI_LED, HIGH);

    // เริ่ม Web Server หากยังไม่ได้เริ่มทำงาน
    if (!serverRunning) {

      server.begin();
      serverRunning = true;

      // แสดงข้อมูลการเชื่อมต่อผ่าน Serial Monitor
      Serial.println("\nWi-Fi Connected!");

      Serial.print("SSID: ");
      Serial.println(WiFi.SSID());

      Serial.print("MAC Address: ");
      Serial.println(WiFi.macAddress());

      Serial.print("IP Address: ");
      Serial.println(WiFi.localIP());

      Serial.print("RSSI: ");
      Serial.print(WiFi.RSSI());
      Serial.println(" dBm");

      // แสดง URL สำหรับเปิดหน้าเว็บ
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
// ฟังก์ชัน setup() ทำงานครั้งเดียวเมื่อเริ่มโปรแกรม
// ==================================================
void setup() {

  // เริ่มต้นการสื่อสารผ่าน Serial ที่ 115200 bps
  Serial.begin(115200);

  // กำหนดขา LED ให้ทำงานเป็นเอาต์พุต
  pinMode(WIFI_LED, OUTPUT);

  // ปิด LED เมื่อเริ่มต้นโปรแกรม
  digitalWrite(WIFI_LED, LOW);

  // กำหนดให้ ESP32 ทำงานในโหมด Station (STA)
  WiFi.mode(WIFI_STA);

  // เปิดใช้งานการเชื่อมต่อ Wi-Fi ใหม่โดยอัตโนมัติ
  WiFi.setAutoReconnect(true);

  // เริ่มต้นเชื่อมต่อเครือข่าย Wi-Fi
  WiFi.begin(ssid, password);

  Serial.print("Connecting to ");
  Serial.println(ssid);

  // ตัวแปรสำหรับนับจำนวนครั้งที่ตรวจสอบการเชื่อมต่อ
  int attempts = 0;

  // รอเชื่อมต่อ Wi-Fi สูงสุดประมาณ 20 วินาที
  while (WiFi.status() != WL_CONNECTED
         && attempts < 40) {

    delay(500);
    Serial.print(".");
    attempts++;
  }

  // กำหนด URL Path ของหน้าเว็บ
  // เมื่อได้รับ HTTP GET Request ที่เส้นทาง "/"
  // ให้เรียกใช้งานฟังก์ชัน handleRoot()
  server.on("/", HTTP_GET, handleRoot);

  // แสดงข้อความหากยังเชื่อมต่อ Wi-Fi ไม่สำเร็จ
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("\nConnection Failed!");
  }

  // ตรวจสอบ Wi-Fi และเริ่ม Web Server
  // หากเชื่อมต่อ Wi-Fi สำเร็จ
  updateWiFiStatus();
}

// ==================================================
// ฟังก์ชัน loop() ทำงานซ้ำอย่างต่อเนื่อง
// ==================================================
void loop() {

  // ตรวจสอบสถานะ Wi-Fi และควบคุม LED กับ Web Server
  updateWiFiStatus();

  // ตรวจสอบและประมวลผล HTTP Request จาก Client
  // เฉพาะเมื่อ Web Server ทำงานอยู่
  if (serverRunning) {
    server.handleClient();
  }

  // หน่วงเวลาเล็กน้อยก่อนทำงานรอบถัดไป
  delay(2);
}
