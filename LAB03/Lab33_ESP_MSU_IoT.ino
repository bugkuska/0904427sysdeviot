#include <WiFi.h>  // เรียกใช้ไลบรารีสำหรับการเชื่อมต่อ Wi-Fi

// กำหนดชื่อเครือข่าย Wi-Fi และรหัสผ่าน
const char* ssid = "@MSU-IoT";
const char* password = "YOUR_PSK";

// กำหนดขา GPIO 2 สำหรับ LED แสดงสถานะ Wi-Fi
const int WIFI_LED = 2;

void setup() {
  // เริ่มต้นการสื่อสารผ่าน Serial ที่ความเร็ว 115200 bps
  Serial.begin(115200);

  // กำหนดขา LED ให้ทำงานเป็นเอาต์พุต
  pinMode(WIFI_LED, OUTPUT);

  // ปิด LED เมื่อเริ่มต้นโปรแกรม
  digitalWrite(WIFI_LED, LOW);

  // กำหนดให้ ESP32 ทำงานในโหมด Station (STA)
  // เพื่อเชื่อมต่อกับ Wireless Access Point
  WiFi.mode(WIFI_STA);

  // เปิดใช้งานการเชื่อมต่อ Wi-Fi ใหม่โดยอัตโนมัติ
  // เมื่อการเชื่อมต่อกับเครือข่ายขาดหาย
  WiFi.setAutoReconnect(true);

  // เริ่มต้นเชื่อมต่อ Wi-Fi โดยใช้ SSID และรหัสผ่าน
  WiFi.begin(ssid, password);

  Serial.print("Connecting to ");
  Serial.println(ssid);

  // ตัวแปรสำหรับนับจำนวนครั้งในการตรวจสอบการเชื่อมต่อ
  int attempts = 0;

  // ตรวจสอบสถานะการเชื่อมต่อทุก ๆ 500 มิลลิวินาที
  // สูงสุด 40 ครั้ง หรือประมาณ 20 วินาที
  while (WiFi.status() != WL_CONNECTED
         && attempts < 40) {

    delay(500);
    Serial.print(".");
    attempts++;
  }

  // ตรวจสอบว่าเชื่อมต่อ Wi-Fi สำเร็จหรือไม่
  if (WiFi.status() == WL_CONNECTED) {

    // เปิด LED เพื่อแสดงว่าเชื่อมต่อ Wi-Fi สำเร็จ
    digitalWrite(WIFI_LED, HIGH);

    Serial.println("\nWi-Fi Connected!");

    // แสดงชื่อเครือข่าย Wi-Fi ที่เชื่อมต่อ
    Serial.print("SSID: ");
    Serial.println(WiFi.SSID());

    // แสดง MAC Address ของ ESP32 ในโหมด Station
    Serial.print("MAC Address: ");
    Serial.println(WiFi.macAddress());

    // แสดง IP Address ที่ได้รับจากเครือข่าย
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());

    // แสดงระดับความแรงของสัญญาณ Wi-Fi
    // RSSI มีหน่วยเป็น dBm
    Serial.print("RSSI: ");
    Serial.print(WiFi.RSSI());
    Serial.println(" dBm");

  } else {

    // ปิด LED เมื่อเชื่อมต่อ Wi-Fi ไม่สำเร็จ
    digitalWrite(WIFI_LED, LOW);

    Serial.println("\nConnection Failed!");
  }
}

void loop() {
  // ตรวจสอบสถานะการเชื่อมต่อ Wi-Fi อย่างต่อเนื่อง
  if (WiFi.status() == WL_CONNECTED) {

    // เปิด LED เมื่อ ESP32 เชื่อมต่อ Wi-Fi อยู่
    digitalWrite(WIFI_LED, HIGH);

  } else {

    // ปิด LED เมื่อ ESP32 ไม่ได้เชื่อมต่อ Wi-Fi
    digitalWrite(WIFI_LED, LOW);
  }

  // หน่วงเวลา 500 มิลลิวินาทีก่อนตรวจสอบครั้งถัดไป
  delay(500);
}
