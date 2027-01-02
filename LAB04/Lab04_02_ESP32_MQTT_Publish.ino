/************************************************************
 * Course: 0904427 System Development with Internet of Things
 * Chapter 4: Communication Protocols for IoT
 * Lab 4.2: ESP32 MQTT Publish
 *
 * Description:
 * โปรแกรมอ่านค่าอุณหภูมิและความชื้นจากเซนเซอร์ DHT
 * จัดโครงสร้างข้อมูลในรูปแบบ JSON และส่งข้อมูลผ่าน MQTT
 * ไปยัง Private MQTT Broker (Eclipse Mosquitto) ทุก 3 วินาที
 *
 * Hardware:
 *   - ESP32-DevKitC V4
 *   - DHT11 หรือ DHT22 (GPIO 4)
 *   - MQTT Status LED (GPIO 2)
 *
 * Required Libraries:
 *   - WiFi (ESP32 Arduino Core)
 *   - PubSubClient by Nick O'Leary
 *   - ArduinoJson by Benoit Blanchon (Version 7.x)
 *   - DHT sensor library by Adafruit
 *   - Adafruit Unified Sensor
 *
 * MQTT Configuration:
 *   Broker : 192.168.1.196
 *   Port   : 1883
 *   Username: ตรงกับ Group ID
 *   Password: รหัสผ่าน MQTT ประจำกลุ่ม (จากผู้สอน)
 *   Topic  : msu/0904427/bc67/group0x/telemetry
 *   QoS    : 0
 *   Retain : false
 *
 * Faculty of Accounting and Management
 * Mahasarakham University
 ************************************************************/

#include <WiFi.h>         // เชื่อมต่อ ESP32 กับเครือข่าย Wi-Fi
#include <PubSubClient.h> // จัดการการเชื่อมต่อและรับส่งข้อความ MQTT
#include <ArduinoJson.h>  // สร้างและจัดการข้อมูลในรูปแบบ JSON
#include <DHT.h>          // อ่านข้อมูลจากเซนเซอร์ DHT11/DHT22
#include <math.h>         // ใช้ฟังก์ชัน isfinite() ตรวจสอบค่าตัวเลข


// ==================================================
// 1. กำหนดค่า Wi-Fi และข้อมูลประจำกลุ่ม
// ==================================================

// ชื่อเครือข่าย Wi-Fi (SSID)
const char* ssid = "@MSU-IoT";

// รหัสผ่านสำหรับเชื่อมต่อเครือข่าย Wi-Fi
// ให้นิสิตแก้ไขก่อน Upload โปรแกรม
// หากเครือข่ายไม่มีรหัสผ่าน ให้กำหนดเป็น ""
const char* password = "YOUR_WIFI_PSK";

// รหัสประจำกลุ่มสำหรับจำแนกข้อมูล MQTT
// เช่น group01, group02, group03
// ให้นิสิตเปลี่ยน group0x เป็นรหัสกลุ่มของตนเอง
const char* group_id = "group888";

// รหัสประจำอุปกรณ์ IoT
// ใช้ระบุว่าแหล่งข้อมูลมาจากอุปกรณ์ใด
const char* device_id = "esp32-01";


// ==================================================
// 2. กำหนดค่า MQTT Broker
// ==================================================

// ที่อยู่ของ Private MQTT Broker (Eclipse Mosquitto)
const char* mqtt_server = "192.168.1.196";

// พอร์ตสำหรับการสื่อสาร MQTT ผ่าน TCP แบบไม่เข้ารหัส TLS
const int mqtt_port = 1883;

// ชื่อผู้ใช้งาน MQTT ต้องตรงกับรหัสประจำกลุ่มตาม ACL
const char* mqtt_user = group_id;

// รหัสผ่าน MQTT ประจำกลุ่มที่ได้รับจากผู้สอน
// ห้ามเผยแพร่รหัสผ่านจริงบน GitHub
const char* mqtt_password = "YOUR_MQTT_PASSWORD";

// พื้นที่สำหรับจัดเก็บชื่อ MQTT Topic
// โปรแกรมจะสร้าง Topic ตามรหัสประจำกลุ่มใน setup()
char mqttTopic[100];

// พื้นที่สำหรับจัดเก็บ MQTT Client ID
// Client ID ของอุปกรณ์แต่ละเครื่องต้องไม่ซ้ำกัน
char clientID[64];

// สร้างออบเจ็กต์ WiFiClient สำหรับการสื่อสารผ่าน TCP/IP
WiFiClient espClient;

// สร้าง MQTT Client โดยใช้ WiFiClient เป็นช่องทางสื่อสาร
PubSubClient mqttClient(espClient);


// ==================================================
// 3. กำหนดขา GPIO และเซนเซอร์
// ==================================================

// GPIO 2 ใช้ควบคุม LED แสดงสถานะ MQTT
const int MQTT_LED = 2;

// GPIO 4 ใช้รับข้อมูลจากเซนเซอร์ DHT
const int DHTPIN = 4;

// กำหนดชนิดของเซนเซอร์ให้ตรงกับอุปกรณ์จริง
// หากใช้ DHT22 ให้เปลี่ยน DHT11 เป็น DHT22
#define DHTTYPE DHT11

// สร้างออบเจ็กต์สำหรับใช้งานเซนเซอร์ DHT
DHT dht(DHTPIN, DHTTYPE);

// ระยะเวลาในการอ่านและส่งข้อมูลเซนเซอร์
// 3,000 มิลลิวินาที เท่ากับ 3 วินาที
const unsigned long SENSOR_INTERVAL = 3000;

// ระยะห่างขั้นต่ำระหว่างการพยายามเชื่อมต่อ MQTT
// 5,000 มิลลิวินาที เท่ากับ 5 วินาที
const unsigned long MQTT_RETRY_INTERVAL = 5000;

// บันทึกเวลาที่อ่านข้อมูลเซนเซอร์ครั้งล่าสุด
unsigned long lastSensorRead = 0;

// บันทึกเวลาที่พยายามเชื่อมต่อ MQTT ครั้งล่าสุด
unsigned long lastMQTTRetry = 0;


// ==================================================
// 4. ฟังก์ชันเชื่อมต่อเครือข่าย Wi-Fi
// ==================================================
void setupWiFi() {

  // กำหนดให้ ESP32 ทำงานในโหมด Station
  // เพื่อเชื่อมต่อกับ Access Point หรือ Wi-Fi Router
  WiFi.mode(WIFI_STA);

  // เปิดใช้งานการเชื่อมต่อ Wi-Fi ใหม่โดยอัตโนมัติ
  // เมื่อการเชื่อมต่อเดิมขาดหาย
  WiFi.setAutoReconnect(true);

  // ตรวจสอบว่าเครือข่าย Wi-Fi มีรหัสผ่านหรือไม่
  if (password[0] == '\0') {

    // เชื่อมต่อเครือข่ายที่ไม่มีรหัสผ่าน
    WiFi.begin(ssid);

  } else {

    // เชื่อมต่อเครือข่ายที่มีรหัสผ่าน
    WiFi.begin(ssid, password);
  }

  // แสดงชื่อเครือข่ายที่กำลังเชื่อมต่อ
  Serial.print("Connecting to Wi-Fi: ");
  Serial.println(ssid);

  // ไม่ใช้ while() รอจนกว่า Wi-Fi จะเชื่อมต่อสำเร็จ
  // เพื่อให้โปรแกรมสามารถทำงานส่วนอื่นต่อไปได้
}


// ==================================================
// 5. ฟังก์ชันเชื่อมต่อ MQTT Broker
// ==================================================
void connectMQTT() {

  // หาก Wi-Fi ยังไม่เชื่อมต่อ ให้จบการทำงานของฟังก์ชัน
  if (WiFi.status() != WL_CONNECTED) return;

  // หาก MQTT เชื่อมต่ออยู่แล้ว ไม่จำเป็นต้องเชื่อมต่อใหม่
  if (mqttClient.connected()) return;

  // อ่านเวลาปัจจุบันนับจาก ESP32 เริ่มทำงาน
  // หน่วยเป็นมิลลิวินาที
  unsigned long now = millis();

  // ตรวจสอบว่าครบช่วงเวลาสำหรับลองเชื่อมต่อใหม่หรือยัง
  // ป้องกันการพยายามเชื่อมต่อ MQTT ถี่เกินไป
  if (now - lastMQTTRetry < MQTT_RETRY_INTERVAL)
    return;

  // บันทึกเวลาที่พยายามเชื่อมต่อครั้งล่าสุด
  lastMQTTRetry = now;

  Serial.printf("Connecting to MQTT Broker %s:%d as %s... ",
                mqtt_server, mqtt_port, mqtt_user);

  // เชื่อมต่อ Private MQTT Broker ด้วย Client ID และบัญชีประจำกลุ่ม
  // Broker ตรวจสอบ Username/Password และกำหนดสิทธิ์ตาม ACL
  if (mqttClient.connect(clientID, mqtt_user, mqtt_password)) {

    // กรณีเชื่อมต่อ MQTT Broker สำเร็จ
    Serial.println("Connected!");
    digitalWrite(MQTT_LED, HIGH);

    // แสดง Topic ที่ใช้สำหรับส่งข้อมูล
    Serial.print("Publish Topic: ");
    Serial.println(mqttTopic);

  } else {

    // กรณีเชื่อมต่อไม่สำเร็จ
    // แสดงรหัสสถานะเพื่อใช้ตรวจสอบสาเหตุ
    Serial.print("Failed, rc=");
    Serial.println(mqttClient.state());
    digitalWrite(MQTT_LED, LOW);
  }
}


// ==================================================
// 6. ฟังก์ชันอ่านข้อมูลเซนเซอร์และส่งผ่าน MQTT
// ==================================================
void publishSensorData() {

  // อ่านเวลาปัจจุบันจาก millis()
  unsigned long now = millis();

  // ตรวจสอบว่าครบ 3 วินาทีแล้วหรือไม่
  // หากยังไม่ครบ ให้จบการทำงานของฟังก์ชัน
  //
  // การใช้ millis() แทน delay(3000) ช่วยให้โปรแกรม
  // สามารถประมวลผลส่วนอื่นได้ระหว่างรออ่านเซนเซอร์
  if (now - lastSensorRead < SENSOR_INTERVAL)
    return;

  // บันทึกเวลาที่อ่านข้อมูลครั้งล่าสุด
  lastSensorRead = now;

  // อ่านค่าอุณหภูมิ หน่วยองศาเซลเซียส (°C)
  float temperature = dht.readTemperature();

  // อ่านค่าความชื้นสัมพัทธ์ หน่วยเปอร์เซ็นต์ (%RH)
  float humidity = dht.readHumidity();

  // ตรวจสอบว่าค่าที่อ่านได้เป็นตัวเลขที่มีค่าจำกัดหรือไม่
  // หากเป็น NaN หรือ Infinity ให้ถือว่าอ่านข้อมูลไม่สำเร็จ
  if (!isfinite(temperature) ||
      !isfinite(humidity)) {

    Serial.println("DHT Sensor Error!");

    // ไม่ส่งข้อมูลที่ผิดพลาดไปยัง MQTT Broker
    return;
  }

  // แสดงค่าอุณหภูมิและความชื้นบน Serial Monitor
  // %.1f หมายถึง แสดงตัวเลขทศนิยม 1 ตำแหน่ง
  // %% หมายถึง แสดงเครื่องหมาย %
  Serial.printf(
    "Temperature: %.1f C | Humidity: %.1f %%RH\n",
    temperature, humidity
  );

  // ตรวจสอบการเชื่อมต่อ MQTT ก่อนส่งข้อมูล
  // แม้ MQTT จะไม่เชื่อมต่อ ESP32 ยังสามารถอ่านเซนเซอร์ได้
  if (!mqttClient.connected()) return;


  // --------------------------------------------------
  // 6.1 สร้างข้อมูลในรูปแบบ JSON
  // --------------------------------------------------

  // สร้าง JsonDocument สำหรับจัดเก็บข้อมูลแบบ Key-Value
  // คำสั่งนี้ใช้กับ ArduinoJson Version 7.x
  JsonDocument doc;

  // เพิ่มรหัสประจำกลุ่ม
  doc["group_id"] = group_id;

  // เพิ่มรหัสประจำอุปกรณ์
  doc["device_id"] = device_id;

  // เพิ่มค่าอุณหภูมิในรูปแบบ Number
  doc["temperature"] = temperature;

  // เพิ่มค่าความชื้นในรูปแบบ Number
  doc["humidity"] = humidity;


  // --------------------------------------------------
  // 6.2 แปลง JsonDocument เป็นข้อความ JSON
  // --------------------------------------------------

  // สร้างพื้นที่สำหรับจัดเก็บข้อความ JSON ขนาด 256 Bytes
  char payload[256];

  // แปลงข้อมูลจาก JsonDocument เป็นข้อความ (String)
  // เพื่อเตรียมส่งเป็น MQTT Payload
  serializeJson(doc, payload, sizeof(payload));

  /*
   * ตัวอย่าง JSON Payload
   *
   * {
   *   "group_id": "group0x",
   *   "device_id": "esp32-01",
   *   "temperature": 27.1,
   *   "humidity": 42
   * }
   */


  // --------------------------------------------------
  // 6.3 ส่งข้อมูลไปยัง MQTT Broker (Publish)
  // --------------------------------------------------

  // รูปแบบคำสั่ง:
  // mqttClient.publish(topic, payload, retained)
  //
  // mqttTopic : หัวข้อที่ใช้ส่งข้อมูล
  // payload   : ข้อความ JSON ที่ต้องการส่ง
  // false     : ไม่ให้ Broker เก็บข้อความแบบ Retained
  //
  // PubSubClient ส่งข้อความแบบ Publish ด้วย QoS 0

  if (mqttClient.publish(mqttTopic, payload, false)) {

    // กรณีไลบรารีรายงานว่าส่งข้อความสำเร็จ
    // ไม่ใช่การยืนยันว่า Broker อนุญาตข้อความตาม ACL
    // หรือ Subscriber ทุกเครื่องได้รับข้อมูลแล้ว
    Serial.print("Published: ");
    Serial.println(payload);

  } else {

    // กรณีไม่สามารถส่งข้อความได้
    Serial.println("Publish Failed!");
  }
}


// ==================================================
// 7. ฟังก์ชัน setup()
// ทำงานเพียงครั้งเดียวเมื่อเปิดเครื่องหรือ Reset ESP32
// ==================================================
void setup() {

  // เริ่มต้นการสื่อสารกับ Serial Monitor
  // กำหนด Baud Rate เป็น 115200
  Serial.begin(115200);

  // กำหนดขา GPIO ของ LED ให้เป็น Output
  pinMode(MQTT_LED, OUTPUT);

  // ปิด LED ในช่วงเริ่มต้นการทำงาน
  digitalWrite(MQTT_LED, LOW);

  // เริ่มต้นการทำงานของเซนเซอร์ DHT
  dht.begin();


  // --------------------------------------------------
  // 7.1 สร้าง MQTT Topic ตามรหัสประจำกลุ่ม
  // --------------------------------------------------

  // snprintf() ใช้สร้างข้อความตามรูปแบบที่กำหนด
  // โดย %s จะถูกแทนที่ด้วยค่าของ group_id
  //
  // ตัวอย่าง:
  // msu/0904427/bc67/group01/telemetry

  snprintf(
    mqttTopic, sizeof(mqttTopic),
    "msu/0904427/bc67/%s/telemetry",
    group_id
  );


  // --------------------------------------------------
  // 7.2 สร้าง MQTT Client ID
  // --------------------------------------------------

  // ใช้รหัสประจำกลุ่มร่วมกับรหัสฮาร์ดแวร์ของ ESP32
  // เพื่อลดโอกาสที่ Client ID จะซ้ำกับอุปกรณ์เครื่องอื่น
  //
  // ESP.getEfuseMac() ใช้อ่านรหัสจาก eFuse MAC ของ ESP32
  //
  // %012llX แสดงตัวเลขฐานสิบหกอย่างน้อย 12 หลัก
  //
  // ตัวอย่าง:
  // bc67-group01-AABBCCDDEEFF

  snprintf(
    clientID, sizeof(clientID),
    "bc67-%s-%012llX",
    group_id,
    (unsigned long long)ESP.getEfuseMac()
  );


  // --------------------------------------------------
  // 7.3 เริ่มต้นการเชื่อมต่อ Wi-Fi และกำหนดค่า MQTT
  // --------------------------------------------------

  // เรียกฟังก์ชันเริ่มต้นการเชื่อมต่อ Wi-Fi
  setupWiFi();

  // กำหนดที่อยู่และพอร์ตของ MQTT Broker
  mqttClient.setServer(mqtt_server, mqtt_port);

  // กำหนดขนาด MQTT Buffer เป็น 512 Bytes
  // ต้องรองรับทั้ง MQTT Header, Topic และ Payload
  mqttClient.setBufferSize(512);

  // กำหนด Socket Timeout เป็น 3 วินาที
  // สำหรับการรอข้อมูลตามกลไกของ PubSubClient
  mqttClient.setSocketTimeout(3);
}


// ==================================================
// 8. ฟังก์ชัน loop()
// ทำงานวนซ้ำตลอดเวลาที่ ESP32 เปิดใช้งาน
// ==================================================
void loop() {
  static bool wifiWasConnected = false;
  bool wifiConnected = WiFi.status() == WL_CONNECTED;

  if (wifiConnected) {
    if (!wifiWasConnected) {
      Serial.print("Wi-Fi connected. IP: ");
      Serial.println(WiFi.localIP());
      lastMQTTRetry = millis() - MQTT_RETRY_INTERVAL;
    }

    // LED ต้องดับระหว่างที่ MQTT ยังไม่เชื่อมต่อ
    if (!mqttClient.connected()) {
      digitalWrite(MQTT_LED, LOW);
      connectMQTT();
    }

    if (mqttClient.connected()) {
      mqttClient.loop();
    }
  } else {
    if (wifiWasConnected) {
      Serial.println("Wi-Fi disconnected!");
      espClient.stop();
    }
  }

  wifiWasConnected = wifiConnected;

  // LED ติดเฉพาะเมื่อ Wi-Fi และ MQTT เชื่อมต่ออยู่
  digitalWrite(MQTT_LED,
    (wifiConnected && mqttClient.connected()) ? HIGH : LOW);

  publishSensorData();

  delay(2);
}
