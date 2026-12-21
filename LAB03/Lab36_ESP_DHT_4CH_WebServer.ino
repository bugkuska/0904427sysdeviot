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
#define RELAY1 25
#define RELAY2 26
#define RELAY3 27
#define RELAY4 33
// Active LOW Relay
#define RELAY_ON LOW
#define RELAY_OFF HIGH
DHT dht(DHTPIN, DHTTYPE);
WebServer server(80);
// Relay Status
String relayStatus(int pin) {
  if (digitalRead(pin) == RELAY_ON) {
    return "ON";
  } else {
    return "OFF";
  }
}

// Create Web Page
void handleRoot() {
  float temperature = dht.readTemperature();
  float humidity = dht.readHumidity();
  String html = "<html><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta http-equiv='refresh' content='3'>";
  html += "</head><body>";
  html += "<h1>IoT Monitoring and Control</h1>";
  // Monitoring Section
  html += "<h2>Environmental Monitoring</h2>";
  if (isnan(temperature) || isnan(humidity)) {
    html += "<p>Sensor Error!</p>";
  } else {
    html += "<p>Temperature: ";
    html += String(temperature, 1);
    html += " &deg;C</p>";
    html += "<p>Humidity: ";
    html += String(humidity, 1);
    html += " %RH</p>";
  }
  html += "<hr>";
  // Control Section
  html += "<h2>Relay Control</h2>";
  // Relay Channel 1
  html += "<p>Relay 1: ";
  html += relayStatus(RELAY1);
  html += " <a href='/r1on'><button>ON</button></a>";
  html += " <a href='/r1off'><button>OFF</button></a></p>";
  // Relay Channel 2
  html += "<p>Relay 2: ";
  html += relayStatus(RELAY2);
  html += " <a href='/r2on'><button>ON</button></a>";
  html += " <a href='/r2off'><button>OFF</button></a></p>";
  // Relay Channel 3
  html += "<p>Relay 3: ";
  html += relayStatus(RELAY3);
  html += " <a href='/r3on'><button>ON</button></a>";
  html += " <a href='/r3off'><button>OFF</button></a></p>";
  // Relay Channel 4
  html += "<p>Relay 4: ";
  html += relayStatus(RELAY4);
  html += " <a href='/r4on'><button>ON</button></a>";
  html += " <a href='/r4off'><button>OFF</button></a></p>";
  html += "<hr>"
  // Network Information
  html += "<p>Wi-Fi: ";
  html += WiFi.SSID();
  html += "</p>";
  html += "<p>IP Address: ";
  html += WiFi.localIP().toString();
  html += "</p>";
  html += "</body></html>";
  server.send(200, "text/html", html);
}
// Return to Main Page
void redirectHome() {
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "");
}
void setup() {

  Serial.begin(115200);
  // Wi-Fi Status LED
  pinMode(WIFI_LED, OUTPUT);
  digitalWrite(WIFI_LED, LOW);
  // Relay Configuration
  pinMode(RELAY1, OUTPUT);
  pinMode(RELAY2, OUTPUT);
  pinMode(RELAY3, OUTPUT);
  pinMode(RELAY4, OUTPUT);
  // All Relays OFF
  digitalWrite(RELAY1, RELAY_OFF);
  digitalWrite(RELAY2, RELAY_OFF);
  digitalWrite(RELAY3, RELAY_OFF);
  digitalWrite(RELAY4, RELAY_OFF);
  // Start DHT Sensor
  dht.begin();
  // Connect Wi-Fi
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

  // Main Page
  server.on("/", handleRoot);
  // Relay Channel 1
  server.on("/r1on", []() {
    digitalWrite(RELAY1, RELAY_ON);
    redirectHome();
  });
  server.on("/r1off", []() {
    digitalWrite(RELAY1, RELAY_OFF);
    redirectHome();
  });
  // Relay Channel 2
  server.on("/r2on", []() {
    digitalWrite(RELAY2, RELAY_ON);
    redirectHome();
  });
  server.on("/r2off", []() {
    digitalWrite(RELAY2, RELAY_OFF);
    redirectHome();
  });
  // Relay Channel 3
  server.on("/r3on", []() {
    digitalWrite(RELAY3, RELAY_ON);
    redirectHome();
  });
  server.on("/r3off", []() {
    digitalWrite(RELAY3, RELAY_OFF);
    redirectHome();
  });
  // Relay Channel 4
  server.on("/r4on", []() {
    digitalWrite(RELAY4, RELAY_ON);
    redirectHome();
  });
  server.on("/r4off", []() {
    digitalWrite(RELAY4, RELAY_OFF);
    redirectHome();
  });
  // Start Web Server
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
