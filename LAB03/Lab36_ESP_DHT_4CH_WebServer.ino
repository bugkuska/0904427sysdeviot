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

// กำหนดขา GPIO สำหรับ Relay Module 4 Channels
#define RELAY1 26      // Relay Channel 1 (IN1)
#define RELAY2 25      // Relay Channel 2 (IN2)
#define RELAY3 33      // Relay Channel 3 (IN3)
#define RELAY4 32      // Relay Channel 4 (IN4)

// กำหนดระดับสัญญาณสำหรับ Relay แบบ Active LOW
#define RELAY_ON LOW   // สัญญาณ LOW สั่งเปิด Relay
#define RELAY_OFF HIGH // สัญญาณ HIGH สั่งปิด Relay

// จัดเก็บหมายเลขขา GPIO ตามลำดับช่องของ Relay
const int relayPins[] = {
  RELAY1, RELAY2, RELAY3, RELAY4
};

// กำหนดจำนวนช่องของ Relay
const int RELAY_COUNT = 4;

// กำหนดสถานะเริ่มต้นให้ Relay ทุกช่องปิด
// false = OFF และ true = ON
bool relayStates[RELAY_COUNT] = {
  false, false, false, false
};

// ==================================================
// สร้างออบเจ็กต์สำหรับเซนเซอร์และ Web Server
// ==================================================
DHT dht(DHTPIN, DHTTYPE);
WebServer server(80);

// ตัวแปรเก็บสถานะการทำงานของ Web Server
bool serverRunning = false;

// ตัวแปรเก็บข้อมูลจากเซนเซอร์
float temperature = NAN;
float humidity = NAN;

// ตัวแปรระบุว่าเริ่มอ่านข้อมูลเซนเซอร์แล้วหรือไม่
bool sensorReady = false;

// ตัวแปรสำหรับควบคุมช่วงเวลาอ่านข้อมูล
unsigned long previousMillis = 0;

// อ่านข้อมูลเซนเซอร์ทุก 3 วินาที
const unsigned long sensorInterval = 3000;

// ==================================================
// ฟังก์ชันควบคุม Relay
// ==================================================
void setRelay(int channel, bool state) {

  // ตรวจสอบหมายเลขช่องให้อยู่ระหว่าง 1 ถึง 4
  if (channel < 1 || channel > RELAY_COUNT) {
    return;
  }

  // แปลงหมายเลขช่องให้เป็นตำแหน่งใน Array
  int index = channel - 1;

  // สั่งเปิดหรือปิด Relay ตามสถานะที่ได้รับ
  if (state == true) {
    digitalWrite(relayPins[index], RELAY_ON);
  } else {
    digitalWrite(relayPins[index], RELAY_OFF);
  }

  // บันทึกสถานะที่โปรแกรมสั่งงาน
  relayStates[index] = state;

  // แสดงผลการควบคุมผ่าน Serial Monitor
  Serial.print("Relay ");
  Serial.print(channel);
  Serial.print(": ");
  Serial.println(state ? "ON" : "OFF");
}

// ==================================================
// ฟังก์ชันปิด Relay ทุกช่อง
// ==================================================
void allRelaysOff() {

  // วนซ้ำเพื่อปิด Relay ช่องที่ 1 ถึง 4
  for (int i = 1; i <= RELAY_COUNT; i++) {
    setRelay(i, false);
  }
}

// ==================================================
// ฟังก์ชันอ่านสถานะของ Relay
// ==================================================
String relayStatus(int channel) {

  // คืนค่าสถานะที่โปรแกรมสั่งงาน Relay
  if (relayStates[channel - 1]) {
    return "ON";
  } else {
    return "OFF";
  }
}

// ==================================================
// ฟังก์ชันอ่านข้อมูลจาก DHT22
// ==================================================
void readSensor() {

  // อ่านเวลาปัจจุบันของระบบ
  unsigned long currentMillis = millis();

  // ตรวจสอบว่าครบเวลา 3 วินาทีแล้วหรือไม่
  if (currentMillis - previousMillis
      >= sensorInterval) {

    // บันทึกเวลาที่อ่านข้อมูลครั้งล่าสุด
    previousMillis = currentMillis;

    // อ่านค่าอุณหภูมิและความชื้นจาก DHT22
    temperature = dht.readTemperature();
    humidity = dht.readHumidity();

    sensorReady = true;

    // ตรวจสอบความถูกต้องของข้อมูล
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
// ฟังก์ชันสร้างปุ่มควบคุม Relay บนหน้าเว็บ
// ==================================================
String createRelayControl(int channel) {

  // สร้างข้อความแสดงหมายเลขช่องของ Relay
  String html = "<p>Relay ";
  html += String(channel);
  html += ": ";

  // แสดงสถานะปัจจุบันของ Relay
  html += relayStatus(channel);
  html += "</p>";

  // สร้าง Form สำหรับส่งคำสั่งเปิด Relay
  // ใช้ HTTP POST เพื่อเปลี่ยนแปลงสถานะอุปกรณ์
  html += "<form method='POST' action='/r";
  html += String(channel);
  html += "on' style='display:inline-block;'>";

  html += "<button type='submit'>ON</button>";
  html += "</form> ";

  // สร้าง Form สำหรับส่งคำสั่งปิด Relay
  html += "<form method='POST' action='/r";
  html += String(channel);
  html += "off' style='display:inline-block;'>";

  html += "<button type='submit'>OFF</button>";
  html += "</form>";

  return html;
}

// ==================================================
// ฟังก์ชันสร้างหน้าเว็บหลัก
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

  // โหลดหน้าเว็บใหม่อัตโนมัติทุก 3 วินาที
  html += "<meta http-equiv='refresh' content='3'>";

  // กำหนดชื่อหน้าเว็บ
  html += "<title>IoT Monitoring and Control</title>";

  html += "</head>";
  html += "<body>";

  // แสดงหัวข้อหลัก
  html += "<h1>IoT Monitoring and Control</h1>";

  // ================================================
  // ส่วนที่ 1: Environmental Monitoring
  // ================================================
  html += "<h2>Environmental Monitoring</h2>";

  // ตรวจสอบว่าเริ่มอ่านข้อมูลเซนเซอร์แล้วหรือไม่
  if (!sensorReady) {

    html += "<p>Waiting for sensor data...</p>";

  } else if (isnan(temperature) || isnan(humidity)) {

    // แสดงข้อความเมื่ออ่านข้อมูลไม่สำเร็จ
    html += "<p>Sensor Error!</p>";

  } else {

    // แสดงอุณหภูมิ ทศนิยม 1 ตำแหน่ง
    html += "<p>Temperature: ";
    html += String(temperature, 1);
    html += " &deg;C</p>";

    // แสดงความชื้น ทศนิยม 1 ตำแหน่ง
    html += "<p>Humidity: ";
    html += String(humidity, 1);
    html += " %RH</p>";
  }

  // สร้างเส้นคั่น
  html += "<hr>";

  // ================================================
  // ส่วนที่ 2: Relay Control
  // ================================================
  html += "<h2>Relay Control</h2>";

  // สร้างปุ่มควบคุม Relay ทั้ง 4 Channels
  for (int i = 1; i <= RELAY_COUNT; i++) {

    html += createRelayControl(i);
  }

  // สร้างเส้นคั่น
  html += "<hr>";

  // ================================================
  // ส่วนที่ 3: Network Information
  // ================================================
  html += "<h2>Network Information</h2>";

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

  // แสดงช่วงเวลาอัปเดตหน้าเว็บ
  html += "<p>Auto Refresh: 3 seconds</p>";

  // ปิดเอกสาร HTML
  html += "</body>";
  html += "</html>";

  // ป้องกัน Browser นำหน้าเว็บเก่าจาก Cache มาแสดง
  server.sendHeader("Cache-Control", "no-store");

  // ส่ง HTTP Response กลับไปยัง Web Browser
  server.send(200, "text/html; charset=UTF-8", html);
}

// ==================================================
// ฟังก์ชันกลับไปยังหน้าเว็บหลัก
// ==================================================
void redirectHome() {

  // กำหนด URL ปลายทางเป็นหน้าแรก
  server.sendHeader("Location", "/");

  // HTTP 303 See Other
  // ให้ Browser กลับไปโหลดหน้าแรกด้วย HTTP GET
  server.send(303, "text/plain", "");
}

// ==================================================
// ฟังก์ชันกำหนด URL สำหรับควบคุม Relay
// ==================================================
void setupRoutes() {

  // กำหนด URL สำหรับแสดงหน้าเว็บหลัก
  server.on("/", HTTP_GET, handleRoot);

  // ================================================
  // Relay Channel 1
  // ================================================
  server.on("/r1on", HTTP_POST, []() {
    setRelay(1, true);
    redirectHome();
  });

  server.on("/r1off", HTTP_POST, []() {
    setRelay(1, false);
    redirectHome();
  });

  // ================================================
  // Relay Channel 2
  // ================================================
  server.on("/r2on", HTTP_POST, []() {
    setRelay(2, true);
    redirectHome();
  });

  server.on("/r2off", HTTP_POST, []() {
    setRelay(2, false);
    redirectHome();
  });

  // ================================================
  // Relay Channel 3
  // ================================================
  server.on("/r3on", HTTP_POST, []() {
    setRelay(3, true);
    redirectHome();
  });

  server.on("/r3off", HTTP_POST, []() {
    setRelay(3, false);
    redirectHome();
  });

  // ================================================
  // Relay Channel 4
  // ================================================
  server.on("/r4on", HTTP_POST, []() {
    setRelay(4, true);
    redirectHome();
  });

  server.on("/r4off", HTTP_POST, []() {
    setRelay(4, false);
    redirectHome();
  });

  // แสดงข้อความเมื่อไม่พบ URL ที่ร้องขอ
  server.onNotFound([]() {
    server.send(404, "text/plain", "Page Not Found");
  });
}

// ==================================================
// ฟังก์ชันตรวจสอบ Wi-Fi และควบคุม Web Server
// ==================================================
void updateWiFiStatus() {

  // ตรวจสอบสถานะการเชื่อมต่อ Wi-Fi
  if (WiFi.status() == WL_CONNECTED) {

    // เปิด LED แสดงสถานะการเชื่อมต่อ
    digitalWrite(WIFI_LED, HIGH);

    // เริ่ม Web Server หากยังไม่ได้ทำงาน
    if (!serverRunning) {

      server.begin();
      serverRunning = true;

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

      Serial.println("Web Server Started!");

      // แสดง URL สำหรับเปิดผ่าน Web Browser
      Serial.print("Open Browser: http://");
      Serial.println(WiFi.localIP());
    }

  } else {

    // ปิด LED เมื่อ Wi-Fi ขาดการเชื่อมต่อ
    digitalWrite(WIFI_LED, LOW);

    // ตรวจสอบว่า Web Server เคยทำงานอยู่หรือไม่
    if (serverRunning) {

      // ปิด Relay ทุกช่องเพื่อความปลอดภัยในการทดลอง
      allRelaysOff();

      // หยุดการทำงานของ Web Server
      server.stop();
      serverRunning = false;

      Serial.println("Wi-Fi Disconnected!");
      Serial.println("All Relays OFF!");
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

  // กำหนดขา Relay ทุกช่องเป็นเอาต์พุต
  // และสั่งปิดทันทีหลังจากกำหนดขา
  for (int i = 0; i < RELAY_COUNT; i++) {

    pinMode(relayPins[i], OUTPUT);
    digitalWrite(relayPins[i], RELAY_OFF);
  }

  // กำหนดสถานะเริ่มต้นให้ Relay ทุกช่องปิด
  allRelaysOff();

  // เริ่มต้นการทำงานของ DHT22
  dht.begin();

  // บันทึกเวลาเริ่มต้นของเซนเซอร์
  previousMillis = millis();

  // กำหนดให้ ESP32 ทำงานในโหมด Station
  WiFi.mode(WIFI_STA);

  // เปิดใช้งานการเชื่อมต่อ Wi-Fi ใหม่อัตโนมัติ
  WiFi.setAutoReconnect(true);

  // เริ่มต้นเชื่อมต่อ Wi-Fi
  WiFi.begin(ssid, password);

  Serial.print("Connecting to ");
  Serial.println(ssid);

  // กำหนดจำนวนครั้งในการตรวจสอบ
  int attempts = 0;

  // รอเชื่อมต่อ Wi-Fi สูงสุดประมาณ 20 วินาที
  while (WiFi.status() != WL_CONNECTED
         && attempts < 40) {

    delay(500);
    Serial.print(".");
    attempts++;
  }

  // กำหนด URL ทั้งหมดของ Web Server
  setupRoutes();

  // แสดงข้อความหากยังเชื่อมต่อไม่สำเร็จ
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

  // อ่านข้อมูล DHT22 ทุก 3 วินาที
  readSensor();

  // ตรวจสอบสถานะ Wi-Fi, LED และ Web Server
  updateWiFiStatus();

  // ตรวจสอบและประมวลผล HTTP Request
  // เฉพาะเมื่อ Web Server กำลังทำงาน
  if (serverRunning) {
    server.handleClient();
  }

  // หน่วงเวลาเล็กน้อยก่อนทำงานรอบถัดไป
  delay(2);
}
