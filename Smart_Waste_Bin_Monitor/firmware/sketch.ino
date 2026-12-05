
#include <WiFi.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <PubSubClient.h>

// Pin configuration
#define TRIG_PIN 5
#define ECHO_PIN 18

// LCD
LiquidCrystal_I2C lcd(0x27, 16, 2);

// Wi-Fi
const char* ssid = "Wokwi-GUEST";
const char* password = "";

// MQTT broker
const char* mqtt_server = "broker.hivemq.com";
const int mqtt_port = 1883;
const char* mqtt_topic = "smartbin/chennai/project01/bin01";

WiFiClient espClient;
PubSubClient client(espClient);

// Bin calibration
const float EMPTY_DISTANCE = 35.0;
const float FULL_DISTANCE = 5.0;

// Read ultrasonic sensor
float getDistance() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(3);

  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long duration = pulseIn(ECHO_PIN, HIGH, 30000);

  if (duration == 0) return -1;

  return duration * 0.0343 / 2.0;
}

// Calculate fill
int calculateFill(float distance) {
  float fill =
    (EMPTY_DISTANCE - distance) /
    (EMPTY_DISTANCE - FULL_DISTANCE) * 100.0;

  return constrain((int)round(fill), 0, 100);
}

// Wi-Fi connection
void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password, 6);

  Serial.print("Connecting to WiFi");

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("\nWiFi Connected!");
  Serial.println(WiFi.localIP());
}

// MQTT connection
void connectMQTT() {
  while (!client.connected()) {
    Serial.print("Connecting to MQTT...");

    String clientId = "SmartBin_ESP32_01";

    if (client.connect(clientId.c_str())) {
      Serial.println("Connected!");
    } else {
      Serial.print("Failed, state=");
      Serial.println(client.state());
      delay(3000);
    }
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();

  lcd.print("SMART WASTE BIN");

  connectWiFi();

  client.setServer(mqtt_server, mqtt_port);

  lcd.clear();
  lcd.print("Connecting MQTT");

  connectMQTT();

  lcd.clear();
  lcd.print("MQTT Connected");
  delay(1500);
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    connectWiFi();
  }

  if (!client.connected()) {
    connectMQTT();
  }

  client.loop();

  float distance = getDistance();

  if (distance < 0 || distance > 45.0) {
    Serial.println("Invalid sensor reading");
    delay(1000);
    return;
  }

  int fill = calculateFill(distance);

  String status;

  if (fill >= 80) {
    status = "FULL";
  } else if (fill >= 50) {
    status = "HALF";
  } else {
    status = "LOW";
  }

  // Create JSON message
  char payload[160];

  snprintf(payload, sizeof(payload),
    "{\"bin_id\":\"BIN01\",\"distance\":%.2f,\"fill\":%d,\"status\":\"%s\"}",
    distance, fill, status.c_str());

  // Publish MQTT message
  bool published = client.publish(mqtt_topic, payload);

  // Serial output
  Serial.println("----------------------");
  Serial.print("Distance: ");
  Serial.print(distance);
  Serial.println(" cm");

  Serial.print("Fill: ");
  Serial.print(fill);
  Serial.println("%");

  Serial.print("Status: ");
  Serial.println(status);

  Serial.print("MQTT Payload: ");
  Serial.println(payload);

  Serial.print("MQTT Publish: ");
  Serial.println(published ? "SUCCESS" : "FAILED");

  // LCD output
  lcd.clear();

  lcd.setCursor(0, 0);
  lcd.print("Fill: ");
  lcd.print(fill);
  lcd.print("%");

  lcd.setCursor(0, 1);
  lcd.print("Status: ");
  lcd.print(status);

  delay(3000);
}
