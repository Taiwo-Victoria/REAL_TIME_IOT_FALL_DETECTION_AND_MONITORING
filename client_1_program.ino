#include <WiFi.h>
#include <PicoMQTT.h>
#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Preferences.h>
#include <esp_random.h>
#include <atomic>

// ===== CLIENT CONFIGURATION =====

#define CLIENT_NUMBER 1

const char* ssid = "FallMonitor";
const char* wifiPassword = "**************";

#if CLIENT_NUMBER == 1

const char* node = "node01";
const char* mqttPassword = "****************";

#else

const char* node = "node02";
const char* mqttPassword = "****************";

#endif

// ===== DETECTION PARAMETERS =====

const float IMPACT_THRESHOLD = 2.5;
const float GYRO_THRESHOLD = 60.0;
const float QUIET_G = 0.15;
const float QUIET_GYRO = 20.0;

const unsigned long VERIFY_MS = 1500;
const unsigned long QUIET_MS = 500;
const unsigned long COOLDOWN_MS = 10000;

// ===== HARDWARE =====

Adafruit_MPU6050 mpu;

Adafruit_SSD1306 display(
  128, 64, &Wire, -1
);

Preferences prefs;

PicoMQTT::Client mqtt("192.168.4.1");

// ===== MQTT TOPICS =====

String telemetryTopic;
String eventTopic;
String statusTopic;

std::atomic<bool> online(false);

// ===== MESSAGE QUEUES =====

struct Message {
  unsigned long created;
  char payload[400];
};

QueueHandle_t telemetryQueue;
QueueHandle_t eventQueue;

// ===== SENSOR VARIABLES =====

float ax, ay, az;
float gx, gy, gz;

float axOffset = 0;
float ayOffset = 0;
float azOffset = 0;

float gxOffset = 0;
float gyOffset = 0;
float gzOffset = 0;

float acceleration = 1.0;
float rotation = 0;

float peak = 0;
float gyroPeak = 0;

unsigned long sampleCount = 0;
unsigned long telemetrySeq = 0;
unsigned long eventCounter = 0;
unsigned long bootID = 0;

unsigned long lastSample = 0;
unsigned long lastDisplay = 0;
unsigned long lastTelemetry = 0;

unsigned long candidateTime = 0;
unsigned long quietTime = 0;
unsigned long alertTime = 0;

enum State {
  NORMAL,
  VERIFY,
  ALERT
};

State state = NORMAL;

// ===== CURRENT STATE =====

const char* stateName() {

  if (state == ALERT)
    return "POSSIBLE_FALL";

  if (state == VERIFY)
    return "VERIFY";

  return "NORMAL";
}

// ===== SENSOR CALIBRATION =====

void calibrateSensor() {

  sensors_event_t a, g, t;

  Serial.println("Keep sensor flat and still");

  for (int i = 0; i < 100; i++) {

    mpu.getEvent(&a, &g, &t);

    axOffset += a.acceleration.x / 9.80665;
    ayOffset += a.acceleration.y / 9.80665;
    azOffset += a.acceleration.z / 9.80665;

    gxOffset += g.gyro.x;
    gyOffset += g.gyro.y;
    gzOffset += g.gyro.z;

    delay(20);
  }

  axOffset /= 100;
  ayOffset /= 100;
  azOffset /= 100;

  azOffset -= (azOffset >= 0 ? 1.0 : -1.0);

  gxOffset /= 100;
  gyOffset /= 100;
  gzOffset /= 100;

  Serial.println("Calibration completed");
}

// ===== CREATE FALL EVENT =====

void createFallEvent(unsigned long now) {

  eventCounter++;

  if (prefs.putULong("seq", eventCounter)
      != sizeof(unsigned long)) {

    Serial.println("WARNING: sequence storage failed");
  }

  Message msg = {};

  msg.created = now;

  snprintf(msg.payload, sizeof(msg.payload),
    "{\"schema_version\":1,"
    "\"device_id\":\"%s\","
    "\"event_id\":\"%s-%08lx-%lu\","
    "\"device_uptime_ms\":%lu,"
    "\"state\":\"POSSIBLE_FALL\","
    "\"accel_peak_g\":%.2f,"
    "\"gyro_peak_dps\":%.2f,"
    "\"post_impact_motion_g\":%.3f,"
    "\"algorithm_version\":\"baseline-1\"}",
    node, node, bootID, eventCounter,
    now, peak, gyroPeak,
    fabs(acceleration - 1.0)
  );

  Serial.print("EVENT,");
  Serial.println(msg.payload);

  if (xQueueSend(eventQueue, &msg, 0) != pdTRUE) {

    Serial.println("WARNING: event queue full");
  }
}

// ===== FALL DETECTION =====

void detectFall(unsigned long now) {

  if (state == NORMAL) {

    if (acceleration > IMPACT_THRESHOLD) {

      state = VERIFY;
      candidateTime = now;
      quietTime = 0;

      peak = acceleration;
      gyroPeak = rotation;

      Serial.printf(
        "CANDIDATE,%s,%lu,%.3f\n",
        node, now, acceleration
      );
    }
  }

  else if (state == VERIFY) {

    peak = max(peak, acceleration);
    gyroPeak = max(gyroPeak, rotation);

    bool quiet =
      fabs(acceleration - 1.0) < QUIET_G &&
      rotation < QUIET_GYRO;

    if (quiet) {

      if (quietTime == 0)
        quietTime = now;

    } else {

      quietTime = 0;
    }

    if (now - candidateTime >= VERIFY_MS) {

      bool inactive =
        quietTime != 0 &&
        now - quietTime >= QUIET_MS;

      if (gyroPeak >= GYRO_THRESHOLD && inactive) {

        state = ALERT;
        alertTime = now;

        createFallEvent(now);

      } else {

        state = NORMAL;

        Serial.printf(
          "REJECTED,%s,%lu\n", node, now
        );
      }
    }
  }

  else if (state == ALERT) {

    if (now - alertTime >= COOLDOWN_MS) {

      state = NORMAL;
    }
  }
}

// ===== CREATE TELEMETRY =====

void createTelemetry(unsigned long now) {

  Message msg = {};

  msg.created = now;

  snprintf(msg.payload, sizeof(msg.payload),
    "{\"schema_version\":1,"
    "\"device_id\":\"%s\","
    "\"boot_id\":\"%08lx\","
    "\"device_uptime_ms\":%lu,"
    "\"sample_count\":%lu,"
    "\"telemetry_seq\":%lu,"
    "\"accel_g\":%.3f,"
    "\"gyro_dps\":%.2f,"
    "\"state\":\"%s\","
    "\"firmware\":\"baseline-1\"}",
    node, bootID, now, sampleCount,
    ++telemetrySeq, acceleration,
    rotation, stateName()
  );

  // Keep the newest telemetry measurement.
  xQueueOverwrite(telemetryQueue, &msg);
}

// ===== NETWORK TASK =====

void networkTask(void* parameter) {

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid, wifiPassword);

  mqtt.client_id = node;
  mqtt.username = node;
  mqtt.password = mqttPassword;

  mqtt.connected_callback = [] {

    online = true;
    Serial.println("MQTT Connected");
  };

  mqtt.disconnected_callback = [] {

    online = false;
    Serial.println("MQTT Disconnected");
  };

  mqtt.begin();

  unsigned long lastWiFi = 0;
  unsigned long lastStatus = 0;
  unsigned long lastAttempt = 0;

  Message pending = {};
  bool hasPending = false;
  int attempts = 0;

  while (true) {

    if (WiFi.status() == WL_CONNECTED) {

      mqtt.loop();

    } else {

      if (online.exchange(false))
        mqtt.disconnect();

      if (millis() - lastWiFi >= 10000) {

        lastWiFi = millis();
        WiFi.reconnect();
      }
    }

    unsigned long now = millis();

    if (!hasPending) {

      if (xQueueReceive(eventQueue, &pending, 0)
          == pdTRUE) {

        hasPending = true;
        attempts = 0;
        lastAttempt = now - 500;
      }
    }

    // Do not transmit very old buffered alerts.

    if (hasPending &&
        now - pending.created >= 60000) {

      Serial.println("WARNING: event expired");
      hasPending = false;
    }

    if (online && WiFi.status() == WL_CONNECTED) {

      // Repeat the same event three times.

      if (hasPending && now - lastAttempt >= 500) {

        lastAttempt = now;

        if (mqtt.publish(
          eventTopic.c_str(), pending.payload)) {

          attempts++;

          if (attempts >= 3)
            hasPending = false;
        }
      }

      Message telemetry;

      if (xQueueReceive(
          telemetryQueue, &telemetry, 0) == pdTRUE) {

        if (now - telemetry.created < 2000) {

          mqtt.publish(
            telemetryTopic.c_str(),
            telemetry.payload
          );
        }
      }

      // Periodic online status.

      if (now - lastStatus >= 2000) {

        lastStatus = now;

        char status[180];

        snprintf(status, sizeof(status),
          "{\"schema_version\":1,"
          "\"device_id\":\"%s\","
          "\"state\":\"ONLINE\","
          "\"device_uptime_ms\":%lu,"
          "\"firmware\":\"baseline-1\"}",
          node, now
        );

        mqtt.publish(statusTopic.c_str(), status);
      }
    }

    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// ===== OLED DISPLAY =====

void updateDisplay() {

  display.clearDisplay();
  display.setCursor(0, 0);
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.print("FALL MONITOR ");
  display.println(CLIENT_NUMBER);

  display.print("Accel: ");
  display.print(acceleration, 2);
  display.println(" g");

  display.print("Gyro: ");
  display.println(rotation, 1);

  if (state == ALERT) {

    display.println("POSSIBLE FALL!");

    display.print("Peak: ");
    display.print(peak, 2);
    display.println(" g");

  } else if (state == VERIFY) {

    display.println("CHECKING FALL...");

  } else {

    display.println("State: NORMAL");
  }

  display.print("WiFi: ");
  display.println(
    WiFi.status() == WL_CONNECTED ? "OK" : "OFF"
  );

  display.print("MQTT: ");
  display.println(
    online ? "ONLINE" : "OFFLINE"
  );

  display.display();
}

// ===== STARTUP =====

void setup() {

  Serial.begin(115200);

  Wire.begin(8, 9);
  Wire.setClock(400000);

  if (!mpu.begin(0x68)) {

    Serial.println("MPU6050 not found");
    while (true) delay(100);
  }

  mpu.setAccelerometerRange(
    MPU6050_RANGE_8_G
  );

  mpu.setGyroRange(
    MPU6050_RANGE_500_DEG
  );

  if (!display.begin(
      SSD1306_SWITCHCAPVCC, 0x3C)) {

    Serial.println("OLED not found");
    while (true) delay(100);
  }

  display.clearDisplay();
  display.setCursor(0, 0);
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.println("Calibrating...");
  display.display();

  if (!prefs.begin("fall", false)) {

    Serial.println("Storage initialization failed");
    while (true) delay(100);
  }

  eventCounter = prefs.getULong("seq", 0);
  bootID = esp_random();

  calibrateSensor();

  telemetryTopic =
    String("iot/fall/") + node + "/telemetry";

  eventTopic =
    String("iot/fall/") + node + "/event";

  statusTopic =
    String("iot/fall/") + node + "/status";

  telemetryQueue = xQueueCreate(1, sizeof(Message));
  eventQueue = xQueueCreate(8, sizeof(Message));

  if (!telemetryQueue || !eventQueue) {

    Serial.println("Queue creation failed");
    while (true) delay(100);
  }

  if (xTaskCreate(
      networkTask, "Network",
      8192, nullptr, 1, nullptr) != pdPASS) {

    Serial.println("Network task creation failed");
    while (true) delay(100);
  }
}

// ===== MAIN SENSOR LOOP =====

void loop() {

  unsigned long now = millis();

  if (now - lastSample >= 20) {

    lastSample = now;
    sampleCount++;

    sensors_event_t a, g, t;

    mpu.getEvent(&a, &g, &t);

    ax = a.acceleration.x / 9.80665 - axOffset;
    ay = a.acceleration.y / 9.80665 - ayOffset;
    az = a.acceleration.z / 9.80665 - azOffset;

    acceleration =
      sqrt(ax*ax + ay*ay + az*az);

    gx = (g.gyro.x - gxOffset) * 57.2958;
    gy = (g.gyro.y - gyOffset) * 57.2958;
    gz = (g.gyro.z - gzOffset) * 57.2958;

    rotation =
      sqrt(gx*gx + gy*gy + gz*gz);

    Serial.printf(
      "RAW,%s,baseline-1,%lu,"
      "%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n",
      node, now, ax, ay, az,
      gx, gy, gz, acceleration
    );

    detectFall(now);
  }

  if (now - lastTelemetry >= 500) {

    lastTelemetry = now;
    createTelemetry(now);
  }

  if (now - lastDisplay >= 200) {

    lastDisplay = now;
    updateDisplay();
  }

  delay(1);
}
