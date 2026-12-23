#include <WiFi.h>  // เรียกใช้ไลบรารีสำหรับการเชื่อมต่อ Wi-Fi

// กำหนดชื่อเครือข่าย Wi-Fi ที่ต้องการเชื่อมต่อ
const char* ssid = "AccBiz_Floor3";

void setup() {
  // เริ่มต้นการสื่อสารผ่าน Serial ที่ความเร็ว 115200 bps
  Serial.begin(115200);

  // กำหนดให้ ESP32 ทำงานในโหมด Station (STA)
  // เพื่อเชื่อมต่อกับ Wireless Access Point
  WiFi.mode(WIFI_STA);

  // เริ่มต้นเชื่อมต่อ Wi-Fi แบบไม่มีรหัสผ่าน
  WiFi.begin(ssid);

  Serial.print("Connecting");

  // ตัวแปรสำหรับนับจำนวนครั้งในการตรวจสอบการเชื่อมต่อ
  int attempts = 0;

  // ตรวจสอบสถานะการเชื่อมต่อทุก ๆ 500 มิลลิวินาที
  // โดยตรวจสอบสูงสุด 40 ครั้ง หรือประมาณ 20 วินาที
  while (WiFi.status() != WL_CONNECTED
         && attempts < 40) {

    delay(500);
    Serial.print(".");
    attempts++;
  }

  // ตรวจสอบว่าเชื่อมต่อ Wi-Fi สำเร็จหรือไม่
  if (WiFi.status() == WL_CONNECTED) {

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

  } else {

    // แสดงข้อความเมื่อเชื่อมต่อ Wi-Fi ไม่สำเร็จ
    Serial.println("\nConnection Failed!");
  }
}

void loop() {
  // ไม่มีคำสั่งที่ต้องทำงานซ้ำ
  // เนื่องจากเป็นการทดลองเชื่อมต่อและตรวจสอบข้อมูล
  // เพียงครั้งเดียวในฟังก์ชัน setup()
}
