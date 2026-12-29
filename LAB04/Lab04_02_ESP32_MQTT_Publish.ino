#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <math.h>

// ==================================================
// 1. กำหนดค่า Wi-Fi และข้อมูลประจำกลุ่ม
// ==================================================
const char* ssid = "@MSU-IoT";
const char* password = "YOUR_WIFI_PSK";

const char* group_id = "group0x";
const char* device_id = "esp32-01";

// ==================================================
// 2. กำหนดค่า MQTT Broker
// ==================================================
const char* mqtt_server = "broker.emqx.io";
const int mqtt_port = 1883;

char mqttTopic[100];
char clientID[64];

WiFiClient espClient;
PubSubClient mqttClient(espClient);

// ==================================================
// 3. กำหนดขา GPIO และเซนเซอร์
// ==================================================
const int WIFI_LED = 2;
const int DHTPIN = 4;

#define DHTTYPE DHT11

DHT dht(DHTPIN, DHTTYPE);

// อ่านและส่งข้อมูลทุก 3 วินาที
const unsigned long SENSOR_INTERVAL = 3000;
const unsigned long MQTT_RETRY_INTERVAL = 5000;

unsigned long lastSensorRead = 0;
unsigned long lastMQTTRetry = 0;

// ==================================================
// 4. เชื่อมต่อ Wi-Fi
// ==================================================
void setupWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);

  if (password[0] == '\0') {
    WiFi.begin(ssid);
  } else {
    WiFi.begin(ssid, password);
  }

  Serial.print("Connecting to Wi-Fi: ");
  Serial.println(ssid);
}

// ==================================================
// 5. เชื่อมต่อ MQTT Broker
// ==================================================
void connectMQTT() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (mqttClient.connected()) return;

  unsigned long now = millis();

  if (now - lastMQTTRetry < MQTT_RETRY_INTERVAL)
    return;

  lastMQTTRetry = now;

  Serial.print("Connecting to MQTT Broker...");

  if (mqttClient.connect(clientID)) {
    Serial.println("Connected!");
    Serial.print("Publish Topic: ");
    Serial.println(mqttTopic);
  } else {
    Serial.print("Failed, rc=");
    Serial.println(mqttClient.state());
  }
}

// ==================================================
// 6. อ่านข้อมูลเซนเซอร์และส่งผ่าน MQTT
// ==================================================
void publishSensorData() {
  unsigned long now = millis();

  if (now - lastSensorRead < SENSOR_INTERVAL)
    return;

  lastSensorRead = now;

  float temperature = dht.readTemperature();
  float humidity = dht.readHumidity();

  if (!isfinite(temperature) ||
      !isfinite(humidity)) {
    Serial.println("DHT Sensor Error!");
    return;
  }

  // แสดงข้อมูลบน Serial Monitor
  Serial.printf(
    "Temperature: %.1f C | Humidity: %.1f %%RH\n",
    temperature, humidity
  );

  if (!mqttClient.connected()) return;

  // สร้างข้อมูล JSON
  JsonDocument doc;

  doc["group_id"] = group_id;
  doc["device_id"] = device_id;
  doc["temperature"] = temperature;
  doc["humidity"] = humidity;

  char payload[256];
  serializeJson(doc, payload, sizeof(payload));

  // Publish ข้อมูลไปยัง MQTT Broker
  if (mqttClient.publish(mqttTopic, payload, false)) {
    Serial.print("Published: ");
    Serial.println(payload);
  } else {
    Serial.println("Publish Failed!");
  }
}

// ==================================================
// 7. setup()
// ==================================================
void setup() {
  Serial.begin(115200);

  pinMode(WIFI_LED, OUTPUT);
  digitalWrite(WIFI_LED, LOW);

  dht.begin();

  // สร้าง MQTT Topic ตามรหัสประจำกลุ่ม
  snprintf(
    mqttTopic, sizeof(mqttTopic),
    "msu/0904427/bc67/%s/telemetry",
    group_id
  );

  // สร้าง Client ID จากรหัสกลุ่มและรหัสชิป
  snprintf(
    clientID, sizeof(clientID),
    "bc67-%s-%012llX",
    group_id,
    (unsigned long long)ESP.getEfuseMac()
  );

  setupWiFi();

  mqttClient.setServer(mqtt_server, mqtt_port);
  mqttClient.setBufferSize(512);
  mqttClient.setSocketTimeout(3);
}

// ==================================================
// 8. loop()
// ==================================================
void loop() {
  if (WiFi.status() == WL_CONNECTED) {
    digitalWrite(WIFI_LED, HIGH);

    connectMQTT();

    if (mqttClient.connected()) {
      mqttClient.loop();
    }
  } else {
    digitalWrite(WIFI_LED, LOW);
  }

  publishSensorData();

  delay(2);
}
