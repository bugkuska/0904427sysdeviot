/************************************************************
 * Course: 0904427 System Development with Internet of Things
 * Chapter 4: Communication Protocols for IoT
 * Lab 4.3: ESP32 MQTT Subscribe and Relay Control
 *
 * Description:
 * อ่านข้อมูลอุณหภูมิและความชื้นจากเซนเซอร์ DHT
 * ส่งข้อมูลผ่าน MQTT และรับคำสั่งควบคุม Relay 4 ช่อง
 * พร้อมรายงานสถานะการทำงานกลับไปยัง MQTT Broker
 *
 * Libraries:
 *   - WiFi
 *   - PubSubClient
 *   - ArduinoJson Version 7.x
 *   - DHT sensor library
 *
 * Faculty of Accounting and Management
 * Mahasarakham University
 ************************************************************/

#include <WiFi.h>         // เชื่อมต่อเครือข่าย Wi-Fi
#include <PubSubClient.h> // รับส่งข้อมูลผ่าน MQTT
#include <ArduinoJson.h>  // สร้างและประมวลผล JSON
#include <DHT.h>          // อ่านข้อมูลจากเซนเซอร์ DHT
#include <math.h>         // ตรวจสอบความถูกต้องของตัวเลข
#include <string.h>       // เปรียบเทียบข้อความด้วย strcmp()


// ==================================================
// 1. กำหนดค่า Wi-Fi และข้อมูลประจำกลุ่ม
// ==================================================

const char* ssid = "@MSU-IoT";
const char* password = "YOUR_WIFI_PSK";

// ให้นิสิตเปลี่ยนเป็นรหัสประจำกลุ่มของตนเอง
const char* group_id = "group0x";

// รหัสประจำอุปกรณ์ IoT
const char* device_id = "esp32-01";


// ==================================================
// 2. กำหนดค่า MQTT Broker
// ==================================================

// Private MQTT Broker (Eclipse Mosquitto) ของรายวิชา
// ทดสอบที่บ้าน: เปลี่ยนเป็น IP ของ Raspberry Pi
const char* mqtt_server = "10.119.96.69";
const int mqtt_port = 1883;

// Username ตรงกับ Group ID ตาม ACL
const char* mqtt_user = group_id;
// รหัสผ่าน MQTT ประจำกลุ่ม (ไม่เผยแพร่รหัสจริงบน GitHub)
const char* mqtt_password = "YOUR_MQTT_PASSWORD";

// ตัวแปรสำหรับจัดเก็บ MQTT Topic แต่ละประเภท
char telemetryTopic[100];
char commandTopic[100];
char stateTopic[100];

// ตัวแปรสำหรับจัดเก็บ MQTT Client ID
char clientID[64];

// สร้าง MQTT Client ผ่านการเชื่อมต่อ TCP/IP
WiFiClient espClient;
PubSubClient mqttClient(espClient);


// ==================================================
// 3. กำหนดขา GPIO และอุปกรณ์
// ==================================================

// LED ติดเมื่อเชื่อมต่อทั้ง Wi-Fi และ MQTT สำเร็จ
const int MQTT_LED = 2;
const int DHTPIN = 4;

// เปลี่ยนเป็น DHT22 หากใช้เซนเซอร์ DHT22
#define DHTTYPE DHT11

DHT dht(DHTPIN, DHTTYPE);

// จำนวน Relay ที่ใช้ในการทดลอง
const int RELAY_COUNT = 4;

// กำหนด GPIO ตามวงจร Smart Warehouse บทที่ 3
const int relayPins[RELAY_COUNT] = {
  26, 25, 33, 32
};

// ชื่ออุปกรณ์แต่ละช่อง
const char* deviceNames[RELAY_COUNT] = {
  "Ventilation Fan",
  "Humidifier",
  "Lighting",
  "Alarm"
};

// Relay ทำงานแบบ Active HIGH
const int RELAY_ON = HIGH;
const int RELAY_OFF = LOW;

// เก็บสถานะที่โปรแกรมกำหนดให้ Relay แต่ละช่อง
// เริ่มต้นปิดทุกช่อง
bool relayStates[RELAY_COUNT] = {
  false, false, false, false
};

// ใช้ระบุว่ามีสถานะใหม่ที่ต้องส่งไปยัง Broker
bool statePending = true;


// ==================================================
// 4. กำหนดช่วงเวลาการทำงาน
// ==================================================

// อ่านและส่งข้อมูลเซนเซอร์ทุก 3 วินาที
const unsigned long SENSOR_INTERVAL = 3000;

// พยายามเชื่อมต่อ MQTT ใหม่โดยเว้นช่วง 5 วินาที
const unsigned long MQTT_RETRY_INTERVAL = 5000;

unsigned long lastSensorRead = 0;
unsigned long lastMQTTRetry = 0;


// ==================================================
// 5. ฟังก์ชันเชื่อมต่อ Wi-Fi
// ==================================================

void setupWiFi() {

  // กำหนดให้ ESP32 ทำงานในโหมด Station
  WiFi.mode(WIFI_STA);

  // เปิดการเชื่อมต่อ Wi-Fi ใหม่โดยอัตโนมัติ
  WiFi.setAutoReconnect(true);

  // รองรับเครือข่ายที่มีและไม่มีรหัสผ่าน
  if (password[0] == '\0') {
    WiFi.begin(ssid);
  } else {
    WiFi.begin(ssid, password);
  }

  Serial.print("Connecting to Wi-Fi: ");
  Serial.println(ssid);
}


// ==================================================
// 6. ฟังก์ชันควบคุม Relay
// ==================================================

void setRelay(int channel, bool on) {

  // ตรวจสอบหมายเลขช่องก่อนเข้าถึง Array
  if (channel < 1 || channel > RELAY_COUNT)
    return;

  // แปลงหมายเลขช่อง 1-4 เป็น Index 0-3
  int index = channel - 1;

  // ส่งสัญญาณ HIGH หรือ LOW ไปยัง Relay
  digitalWrite(
    relayPins[index],
    on ? RELAY_ON : RELAY_OFF
  );

  // บันทึกสถานะที่โปรแกรมกำหนดให้ Relay
  relayStates[index] = on;

  // แสดงผลการควบคุมบน Serial Monitor
  Serial.printf(
    "Relay %d (%s): %s\n",
    channel,
    deviceNames[index],
    on ? "ON" : "OFF"
  );

  // แจ้งว่ามีข้อมูลสถานะที่ต้องส่งกลับ
  statePending = true;
}


// ฟังก์ชันปิด Relay ทุกช่อง
void allRelaysOff() {

  for (int i = 0; i < RELAY_COUNT; i++) {

    digitalWrite(relayPins[i], RELAY_OFF);

    // บันทึกเฉพาะกรณีที่สถานะเปลี่ยน
    if (relayStates[i]) {
      relayStates[i] = false;
      statePending = true;
    }
  }
}


// ==================================================
// 7. ฟังก์ชันส่งสถานะ Relay ผ่าน MQTT
// ==================================================

void publishRelayState() {

  // ไม่ส่งข้อมูลหาก MQTT ยังไม่เชื่อมต่อ
  if (!mqttClient.connected()) return;

  // ส่งเฉพาะเมื่อมีข้อมูลสถานะที่ต้องรายงาน
  if (!statePending) return;

  // สร้างข้อมูล JSON
  JsonDocument doc;

  doc["group_id"] = group_id;
  doc["device_id"] = device_id;

  // เพิ่มสถานะ Relay ทั้ง 4 ช่อง
  doc["relay1"] = relayStates[0];
  doc["relay2"] = relayStates[1];
  doc["relay3"] = relayStates[2];
  doc["relay4"] = relayStates[3];

  // แปลง JSON เป็นข้อความสำหรับส่งผ่าน MQTT
  char payload[256];
  serializeJson(doc, payload, sizeof(payload));

  // ส่งข้อมูลไปยัง Topic state
  // true หมายถึง ให้ Broker เก็บสถานะล่าสุดสำหรับผู้สมัครรับใหม่
  if (mqttClient.publish(stateTopic, payload, true)) {

    Serial.print("State Published: ");
    Serial.println(payload);

    // ส่งสถานะแล้ว ไม่จำเป็นต้องส่งซ้ำ
    // จนกว่าจะมีคำสั่งใหม่หรือเชื่อมต่อใหม่
    statePending = false;

  } else {

    Serial.println("State Publish Failed!");
  }
}


// ==================================================
// 8. Callback Function สำหรับรับข้อมูล MQTT
// ==================================================

// ฟังก์ชันนี้จะถูกเรียกเมื่อ ESP32 ได้รับข้อความ
// จาก MQTT Broker ใน Topic ที่สมัครรับข้อมูลไว้

void mqttCallback(
  char* topic,
  byte* payload,
  unsigned int length
) {

  Serial.print("Message Received: ");
  Serial.println(topic);

  // ตรวจสอบว่าข้อความมาจาก Topic command หรือไม่
  if (strcmp(topic, commandTopic) != 0)
    return;

  // จำกัดขนาดข้อความคำสั่ง
  if (length == 0 || length > 256) {
    Serial.println("Invalid Payload Length!");
    return;
  }

  // ------------------------------------------------
  // 8.1 แปลงข้อความ JSON
  // ------------------------------------------------

  JsonDocument doc;

  // แปลง MQTT Payload เป็น JsonDocument
  // โดยระบุความยาวของข้อมูลที่ได้รับ
  DeserializationError error =
    deserializeJson(doc, payload, length);

  // ตรวจสอบความถูกต้องของ JSON
  if (error) {
    Serial.print("JSON Error: ");
    Serial.println(error.c_str());
    return;
  }

  // ------------------------------------------------
  // 8.2 ตรวจสอบข้อมูลคำสั่งควบคุม
  // ------------------------------------------------

  // channel ต้องเป็นจำนวนเต็ม
  // relay ต้องเป็น Boolean
  if (!doc["channel"].is<int>() ||
      !doc["relay"].is<bool>()) {

    Serial.println("Invalid Command Format!");
    return;
  }

  // อ่านค่าจาก JSON
  int channel = doc["channel"].as<int>();
  bool relay = doc["relay"].as<bool>();

  // ตรวจสอบหมายเลขช่อง Relay
  if (channel < 1 || channel > RELAY_COUNT) {

    Serial.println("Invalid Relay Channel!");
    return;
  }

  // ------------------------------------------------
  // 8.3 ประมวลผลคำสั่งควบคุม
  // ------------------------------------------------

  // ควบคุม Relay ตามช่องและสถานะที่ได้รับ
  setRelay(channel, relay);

  // ฟังก์ชัน setRelay() จะกำหนด statePending = true
  // เพื่อให้ loop() ส่งสถานะกลับไปยัง MQTT Broker
}


// ==================================================
// 9. ฟังก์ชันเชื่อมต่อ MQTT Broker
// ==================================================

void connectMQTT() {

  // ต้องเชื่อมต่อ Wi-Fi ก่อน
  if (WiFi.status() != WL_CONNECTED) return;

  // หากเชื่อมต่อ MQTT อยู่แล้ว ไม่ต้องเชื่อมต่อใหม่
  if (mqttClient.connected()) return;

  unsigned long now = millis();

  // เว้นช่วงการพยายามเชื่อมต่อ MQTT
  if (now - lastMQTTRetry < MQTT_RETRY_INTERVAL)
    return;

  lastMQTTRetry = now;

  Serial.printf("Connecting to MQTT Broker %s:%d as %s... ", mqtt_server, mqtt_port, mqtt_user);

  // เชื่อมต่อ Private Broker ด้วย Client ID และบัญชีประจำกลุ่ม
  if (mqttClient.connect(clientID, mqtt_user, mqtt_password)) {

    Serial.println("Connected!");

    // สมัครรับคำสั่งควบคุมจาก Topic command
    // กำหนด Subscription QoS เป็น 0
    if (mqttClient.subscribe(commandTopic, 0)) {

      Serial.print("Subscribe requested: ");
      Serial.println(commandTopic);

      // ส่งสถานะปัจจุบันหลังเชื่อมต่อสำเร็จ
      statePending = true;

    } else {

      Serial.println("Subscribe Failed!");

      // ยกเลิกการเชื่อมต่อเพื่อให้ลองใหม่ภายหลัง
      mqttClient.disconnect();
    }

  } else {

    Serial.print("Failed, rc=");
    Serial.println(mqttClient.state());
  }
}


// ==================================================
// 10. ฟังก์ชันอ่านและส่งข้อมูลเซนเซอร์
// ==================================================

void publishSensorData() {

  unsigned long now = millis();

  // อ่านข้อมูลทุก 3 วินาทีด้วย millis()
  if (now - lastSensorRead < SENSOR_INTERVAL)
    return;

  lastSensorRead = now;

  // อ่านข้อมูลจากเซนเซอร์ DHT
  float temperature = dht.readTemperature();
  float humidity = dht.readHumidity();

  // ตรวจสอบความถูกต้องของข้อมูล
  if (!isfinite(temperature) ||
      !isfinite(humidity)) {

    Serial.println("DHT Sensor Error!");
    return;
  }

  // แสดงค่าที่ตรวจวัดได้บน Serial Monitor
  Serial.printf(
    "Temperature: %.1f C | Humidity: %.1f %%RH\n",
    temperature, humidity
  );

  // ตรวจสอบการเชื่อมต่อก่อนส่งข้อมูล
  if (WiFi.status() != WL_CONNECTED || !mqttClient.connected()) return;

  // สร้างข้อมูล JSON
  JsonDocument doc;

  doc["group_id"] = group_id;
  doc["device_id"] = device_id;
  doc["temperature"] = temperature;
  doc["humidity"] = humidity;

  char payload[256];

  serializeJson(doc, payload, sizeof(payload));

  // ส่งข้อมูลไปยัง Topic telemetry
  if (mqttClient.publish(
        telemetryTopic, payload, false)) {

    Serial.print("Telemetry Published: ");
    Serial.println(payload);

  } else {

    Serial.println("Telemetry Publish Failed!");
  }
}


// ==================================================
// 11. ฟังก์ชัน setup()
// ==================================================

void setup() {

  Serial.begin(115200);

  // กำหนดขา LED แสดงสถานะ MQTT
  pinMode(MQTT_LED, OUTPUT);
  digitalWrite(MQTT_LED, LOW);

  // กำหนด GPIO ของ Relay ทุกช่องเป็น Output
  // และกำหนดสถานะเริ่มต้นเป็น OFF
  for (int i = 0; i < RELAY_COUNT; i++) {

    pinMode(relayPins[i], OUTPUT);
    digitalWrite(relayPins[i], RELAY_OFF);
  }

  // เริ่มต้นเซนเซอร์ DHT
  dht.begin();

  // ------------------------------------------------
  // 11.1 สร้าง MQTT Topic ตามรหัสประจำกลุ่ม
  // ------------------------------------------------

  snprintf(
    telemetryTopic, sizeof(telemetryTopic),
    "msu/0904427/bc67/%s/telemetry",
    group_id
  );

  snprintf(
    commandTopic, sizeof(commandTopic),
    "msu/0904427/bc67/%s/command",
    group_id
  );

  snprintf(
    stateTopic, sizeof(stateTopic),
    "msu/0904427/bc67/%s/state",
    group_id
  );

  // สร้าง Client ID จากรหัสกลุ่มและรหัสชิป ESP32
  snprintf(
    clientID, sizeof(clientID),
    "bc67-%s-%012llX",
    group_id,
    (unsigned long long)ESP.getEfuseMac()
  );

  // ------------------------------------------------
  // 11.2 กำหนดค่า Wi-Fi และ MQTT
  // ------------------------------------------------

  setupWiFi();

  mqttClient.setServer(mqtt_server, mqtt_port);

  // กำหนด Callback Function สำหรับรับข้อความ
  mqttClient.setCallback(mqttCallback);

  // กำหนดขนาด MQTT Buffer
  mqttClient.setBufferSize(512);

  // กำหนด Socket Timeout เป็น 3 วินาที
  mqttClient.setSocketTimeout(3);

  // แสดง Topic ที่ใช้ในการฝึกปฏิบัติ
  Serial.println("MQTT Topics:");

  Serial.println(telemetryTopic);
  Serial.println(commandTopic);
  Serial.println(stateTopic);
}


// ==================================================
// 12. ฟังก์ชัน loop()
// ==================================================

void loop() {

  // แสดงสถานะเครือข่ายเมื่อมีการเปลี่ยนแปลง หรือทุก 5 วินาทีหากยังไม่เชื่อมต่อ
  static int lastWiFiStatus = -1;
  static unsigned long lastWiFiLog = 0;
  int wifiStatus = WiFi.status();
  if (wifiStatus != lastWiFiStatus ||
      (wifiStatus != WL_CONNECTED && millis() - lastWiFiLog >= 5000)) {
    lastWiFiStatus = wifiStatus;
    lastWiFiLog = millis();
    Serial.print("WiFi Status: ");
    Serial.println(wifiStatus);
    if (wifiStatus == WL_CONNECTED) {
      Serial.print("IP Address: ");
      Serial.println(WiFi.localIP());
    }
  }

  // ตรวจสอบสถานะ Wi-Fi
  if (WiFi.status() == WL_CONNECTED) {


    // เมื่อพบว่า MQTT ขาดการเชื่อมต่อ
    // ให้ปิด Relay ก่อนพยายามเชื่อมต่อใหม่
    if (!mqttClient.connected()) {
      digitalWrite(MQTT_LED, LOW);
      allRelaysOff();
      connectMQTT();
    }

    if (mqttClient.connected()) {

      // ประมวลผลการรับส่งข้อความ MQTT
      // และเรียก Callback เมื่อมีข้อความเข้ามา
      mqttClient.loop();
    }

    // ตรวจสอบการเชื่อมต่อหลังประมวลผล MQTT
    if (mqttClient.connected()) {

      // ส่งสถานะเมื่อมีคำสั่งหรือเชื่อมต่อใหม่
      publishRelayState();

    } else {

      allRelaysOff();
    }

  } else {

    digitalWrite(MQTT_LED, LOW);
    // ตัด TCP เดิมเพื่อให้เชื่อมต่อและ Subscribe ใหม่เมื่อ Wi-Fi กลับมา
    espClient.stop();

    // ปิด Relay เมื่อพบว่า Wi-Fi ขาดการเชื่อมต่อ
    allRelaysOff();
  }

  // อ่านและส่งข้อมูลเซนเซอร์ตามช่วงเวลาที่กำหนด
  publishSensorData();

  // LED แสดงสถานะ MQTT ไม่ใช่เพียงสถานะ Wi-Fi
  digitalWrite(MQTT_LED,
    (WiFi.status() == WL_CONNECTED && mqttClient.connected()) ? HIGH : LOW);

  delay(2);
}
