#include <WiFi.h>
#include <PicoMQTT.h>

const char* ssid = "FallMonitor";
const char* password = "fallmonitor2026";

PicoMQTT::Server mqtt;

void setup() {
  Serial.begin(115200);

  WiFi.mode(WIFI_AP);

  if (!WiFi.softAP(ssid, password)) {
    Serial.println("WiFi AP failed");
    while (true) delay(1000);
  }

  Serial.println("WiFi Network Created");

  Serial.print("Broker IP: ");
  Serial.println(WiFi.softAPIP());

  mqtt.subscribe("#",
    [](const char* topic, const char* payload) {

      Serial.print("Topic: ");
      Serial.println(topic);

      Serial.print("Message: ");
      Serial.println(payload);
    }
  );

  mqtt.begin();

  Serial.println("ESP32 MQTT Broker Running");
}

void loop() {
  mqtt.loop();
}