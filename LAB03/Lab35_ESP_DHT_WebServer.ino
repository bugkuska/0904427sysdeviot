#include <WiFi.h>       // ไลบรารีสำหรับเชื่อมต่อ Wi-Fi
#include <WebServer.h>  // ไลบรารีสำหรับสร้าง Web Server
#include <DHT.h>        // ไลบรารีสำหรับอ่านข้อมูล DHT22

// ==================================================
// กำหนดค่าการเชื่อมต่อ Wi-Fi
// ==================================================
const char* ssid = "@MSU-IoT";
const char* password = "YOUR_PSK";

// ==================================================
// กำหนดขา GPIO และชนิดของเซนเซอร์
// ==================================================
#define WIFI_LED 2     // LED แสดงสถานะ Wi-Fi
#define DHTPIN 4       // ขา DATA ของ DHT22
#define DHTTYPE DHT22  // กำหนดชนิดของเซนเซอร์

// สร้างออบเจ็กต์สำหรับใช้งานเซนเซอร์ DHT22
DHT dht(DHTPIN, DHTTYPE);

// สร้าง HTTP Web Server ที่พอร์ต 80
WebServer server(80);

// ตัวแปรเก็บสถานะการทำงานของ Web Server
bool serverRunning = false;

// ตัวแปรสำหรับเก็บข้อมูลจากเซนเซอร์
// NAN หมายถึงยังไม่มีค่าตัวเลขที่ถูกต้อง
float temperature = NAN;
float humidity = NAN;

// ตัวแปรระบุว่าได้เริ่มอ่านข้อมูลเซนเซอร์แล้วหรือไม่
bool sensorReady = false;

// ตัวแปรสำหรับควบคุมช่วงเวลาอ่านข้อมูลเซนเซอร์
unsigned long previousMillis = 0;

// กำหนดช่วงเวลาอ่านข้อมูลทุก 3,000 มิลลิวินาที
const unsigned long sensorInterval = 3000;

// ==================================================
// ฟังก์ชันอ่านข้อมูลอุณหภูมิและความชื้น
// ==================================================
void readSensor() {

  // อ่านเวลาปัจจุบันนับจากเริ่มต้นโปรแกรม
  unsigned long currentMillis = millis();

  // ตรวจสอบว่าครบช่วงเวลา 3 วินาทีแล้วหรือไม่
  if (currentMillis - previousMillis >= sensorInterval) {

    // บันทึกเวลาที่อ่านข้อมูลครั้งล่าสุด
    previousMillis = currentMillis;

    // อ่านค่าอุณหภูมิ หน่วยองศาเซลเซียส
    temperature = dht.readTemperature();

    // อ่านค่าความชื้นสัมพัทธ์ หน่วยเปอร์เซ็นต์
    humidity = dht.readHumidity();

    sensorReady = true;

    // ตรวจสอบความถูกต้องของข้อมูลจากเซนเซอร์
    if (isnan(temperature) || isnan(humidity)) {

      Serial.println("Sensor Error!");

    } else {

      // แสดงข้อมูลเซนเซอร์ผ่าน Serial Monitor
      Serial.print("Temperature: ");
      Serial.print(temperature, 1);
      Serial.print(" C | Humidity: ");
      Serial.print(humidity, 1);
      Serial.println(" %RH");
    }
  }
}

// ==================================================
// ฟังก์ชันสร้างหน้าเว็บและส่งข้อมูลไปยัง Web Browser
// ==================================================
void handleRoot() {

  // เริ่มต้นสร้างเอกสาร HTML
  String html = "<!DOCTYPE html>";
  html += "<html lang='en'>";
  html += "<head>";

  // กำหนดรูปแบบการเข้ารหัสอักขระ
  html += "<meta charset='UTF-8'>";

  // รองรับการแสดงผลบนสมาร์ตโฟน
  html += "<meta name='viewport' ";
  html += "content='width=device-width, initial-scale=1.0'>";

  // กำหนดให้หน้าเว็บโหลดใหม่อัตโนมัติทุก 3 วินาที
  html += "<meta http-equiv='refresh' content='3'>";

  // กำหนดชื่อหน้าเว็บ
  html += "<title>IoT Monitoring System</title>";

  html += "</head>";
  html += "<body>";

  // แสดงหัวข้อหลักของหน้าเว็บ
  html += "<h1>IoT Monitoring System</h1>";
  html += "<h2>Temperature and Humidity</h2>";

  // ตรวจสอบว่าเซนเซอร์เริ่มอ่านข้อมูลแล้วหรือไม่
  if (!sensorReady) {

    html += "<p>Waiting for sensor data...</p>";

  } else if (isnan(temperature) || isnan(humidity)) {

    // แสดงข้อความเมื่ออ่านข้อมูลเซนเซอร์ไม่สำเร็จ
    html += "<p>Sensor Error!</p>";

  } else {

    // แสดงอุณหภูมิ โดยกำหนดทศนิยม 1 ตำแหน่ง
    html += "<p>Temperature: ";
    html += String(temperature, 1);
    html += " &deg;C</p>";

    // แสดงความชื้น โดยกำหนดทศนิยม 1 ตำแหน่ง
    html += "<p>Humidity: ";
    html += String(humidity, 1);
    html += " %RH</p>";
  }

  // สร้างเส้นคั่นระหว่างข้อมูล
  html += "<hr>";

  // แสดงข้อมูลการเชื่อมต่อเครือข่าย
  html += "<h2>Network Information</h2>";

  // แสดงชื่อเครือข่าย Wi-Fi
  html += "<p>Wi-Fi: ";
  html += WiFi.SSID();
  html += "</p>";

  // แสดง IP Address ของ ESP32
  html += "<p>IP Address: ";
  html += WiFi.localIP().toString();
  html += "</p>";

  // แสดงระยะเวลาในการอัปเดตหน้าเว็บ
  html += "<p>Auto Refresh: 3 seconds</p>";

  // ปิดเอกสาร HTML
  html += "</body>";
  html += "</html>";

  // ส่ง HTTP Response กลับไปยัง Web Browser
  // 200 หมายถึง OK หรือดำเนินการสำเร็จ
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

      // แสดงชื่อเครือข่าย
      Serial.print("SSID: ");
      Serial.println(WiFi.SSID());

      // แสดง MAC Address
      Serial.print("MAC Address: ");
      Serial.println(WiFi.macAddress());

      // แสดง IP Address
      Serial.print("IP Address: ");
      Serial.println(WiFi.localIP());

      // แสดงสถานะการทำงานของ Web Server
      Serial.println("Web Server Started!");

      // แสดง URL สำหรับเปิดผ่าน Web Browser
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

  // กำหนดขา LED ให้ทำงานเป็นเอาต์พุต
  pinMode(WIFI_LED, OUTPUT);

  // ปิด LED เมื่อเริ่มต้นโปรแกรม
  digitalWrite(WIFI_LED, LOW);

  // เริ่มต้นการทำงานของเซนเซอร์ DHT22
  dht.begin();

  // บันทึกเวลาเริ่มต้นของเซนเซอร์
  previousMillis = millis();

  // กำหนดให้ ESP32 ทำงานในโหมด Station
  WiFi.mode(WIFI_STA);

  // เปิดใช้งานการเชื่อมต่อ Wi-Fi ใหม่อัตโนมัติ
  WiFi.setAutoReconnect(true);

  // เริ่มต้นเชื่อมต่อเครือข่าย Wi-Fi
  WiFi.begin(ssid, password);

  Serial.print("Connecting to ");
  Serial.println(ssid);

  // ตัวแปรสำหรับนับจำนวนครั้งในการตรวจสอบ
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

  // แสดงข้อความหากยังเชื่อมต่อ Wi-Fi ไม่สำเร็จ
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

  // อ่านข้อมูลเซนเซอร์ทุก 3 วินาที
  readSensor();

  // ตรวจสอบสถานะ Wi-Fi, LED และ Web Server
  updateWiFiStatus();

  // ประมวลผล HTTP Request จาก Web Browser
  // เฉพาะเมื่อ Web Server กำลังทำงาน
  if (serverRunning) {
    server.handleClient();
  }

  // หน่วงเวลาเล็กน้อยก่อนทำงานรอบถัดไป
  delay(2);
}
