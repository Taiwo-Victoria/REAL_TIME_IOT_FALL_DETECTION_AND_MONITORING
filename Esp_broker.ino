#include <WiFi.h>
#include <PicoMQTT.h>
#include <cstring>

// ===== CONFIGURATION =====

const char* ssid = "FallMonitor";
const char* wifiPassword = "**************";

const char* node1Password = "**************";
const char* node2Password = "**************";
const char* dashboardPassword = "***************";

// ===== AUTHENTICATION =====

class SecureBroker : public PicoMQTT::Server {

protected:

  PicoMQTT::ConnectReturnCode auth(
    const char* client_id,
    const char* username,
    const char* password
  ) override {

    if (!username || !password) {
      return PicoMQTT::CRC_BAD_USERNAME_OR_PASSWORD;
    }

    bool valid =
      (strcmp(username, "node01") == 0 &&
       strcmp(password, node1Password) == 0)
      ||
      (strcmp(username, "node02") == 0 &&
       strcmp(password, node2Password) == 0)
      ||
      (strcmp(username, "dashboard") == 0 &&
       strcmp(password, dashboardPassword) == 0);

    if (valid) {
      Serial.printf("Accepted: %s\n", client_id);
      return PicoMQTT::CRC_ACCEPTED;
    }

    Serial.println("Unauthorized connection");

    return PicoMQTT::CRC_BAD_USERNAME_OR_PASSWORD;
  }
};

SecureBroker mqtt;

// ===== STARTUP =====

void setup() {

  Serial.begin(115200);

  WiFi.mode(WIFI_AP);

  IPAddress ip(192, 168, 4, 1);
  IPAddress mask(255, 255, 255, 0);

  WiFi.softAPConfig(ip, ip, mask);

  if (!WiFi.softAP(ssid, wifiPassword)) {

    Serial.println("WiFi AP failed");

    while (true) delay(1000);
  }

  Serial.print("Broker IP: ");
  Serial.println(WiFi.softAPIP());

  mqtt.subscribe("iot/fall/#",
    [](const char* topic, const char* payload) {

      Serial.println(topic);
      Serial.println(payload);

    }
  );

  mqtt.begin();

  Serial.println("ESP32 MQTT Broker Running");
}

void loop() {

  mqtt.loop();
  delay(1);
}
