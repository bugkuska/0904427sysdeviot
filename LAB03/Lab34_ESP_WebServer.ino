#include <WiFi.h>
#include <WebServer.h>
const char* ssid = "@MSU-IoT";
const char* password = "YOUR_PSK";

const int WIFI_LED = 2;
// Create Web Server on Port 80
WebServer server(80);
// Create Web Page
void handleRoot() {
  String html = "<html><body>";
  html += "<h1>ESP32 Web Server</h1>";
  html += "<h2>Internet of Things Laboratory</h2>";
  html += "<p>Wi-Fi: ";
  html += WiFi.SSID();
  html += "</p>";
  html += "<p>MAC Address: ";
  html += WiFi.macAddress();
  html += "</p>";
  html += "<p>IP Address: ";
  html += WiFi.localIP().toString();
  html += "</p>";
  html += "<p>RSSI: ";
  html += String(WiFi.RSSI());
  html += " dBm</p>";

  html += "</body></html>";

  server.send(200, "text/html", html);
}
void setup() {
  Serial.begin(115200);

  pinMode(WIFI_LED, OUTPUT);
  digitalWrite(WIFI_LED, LOW);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid, password);
  Serial.print("Connecting to ");
  Serial.println(ssid)
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  digitalWrite(WIFI_LED, HIGH);
  Serial.println("\nWi-Fi Connected!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
  // Define URL
  server.on("/", handleRoot);
  // Start Web Server
  server.begin()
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
