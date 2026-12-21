#include <WiFi.h>
#include <WebServer.h>
#include <DHT.h>

// Wi-Fi Configuration
const char* ssid = "@MSU-IoT";
const char* password = "YOUR_PSK";

// GPIO Configuration
#define WIFI_LED 2
#define DHTPIN 4
#define DHTTYPE DHT22

// Create Objects
DHT dht(DHTPIN, DHTTYPE);
WebServer server(80);

// Create Web Page
void handleRoot() {

  float temperature = dht.readTemperature();
  float humidity = dht.readHumidity();

  String html = "<html><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta http-equiv='refresh' content='3'>";
  html += "</head><body>";

  html += "<h1>IoT Monitoring System</h1>";
  html += "<h2>Temperature and Humidity</h2>";

  if (isnan(temperature) || isnan(humidity)) {

    html += "<p>Sensor Error!</p>";

  } else {

    html += "<p>Temperature: ";
    html += String(temperature, 1);
    html += " &deg;C</p>";

    html += "<p>Humidity: ";
    html += String(humidity, 1);
    html += " %RH</p>";

    Serial.print("Temperature: ");
    Serial.print(temperature);
    Serial.print(" C | Humidity: ");
    Serial.print(humidity);
    Serial.println(" %RH");
  }

  html += "<hr>";

  html += "<p>Wi-Fi: ";
  html += WiFi.SSID();
  html += "</p>";

  html += "<p>IP Address: ";
  html += WiFi.localIP().toString();
  html += "</p>";

  html += "<p>Auto Refresh: 3 seconds</p>";
  html += "</body></html>";

  server.send(200, "text/html", html);
}

void setup() {

  Serial.begin(115200);

  pinMode(WIFI_LED, OUTPUT);
  digitalWrite(WIFI_LED, LOW);

  dht.begin();

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid, password);

  Serial.print("Connecting to ");
  Serial.println(ssid);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  digitalWrite(WIFI_LED, HIGH);

  Serial.println("\nWi-Fi Connected!");

  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  server.on("/", handleRoot);
  server.begin();

  Serial.println("Web Server Started!");

  Serial.print("Open Browser: http://");
  Serial.println(WiFi.localIP());
}

void loop() {

  if (WiFi.status() == WL_CONNECTED) {
    digitalWrite(WIFI_LED, HIGH);
    server.handleClient();
  } else {
    digitalWrite(WIFI_LED, LOW);
  }

  delay(2);
}
