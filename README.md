### Real Time IOT Fall Detection and Monitoring System

This project develops a distributed IoT prototype for possible fall detection using two ESP32-S3 sensor nodes, MPU6050 inertial sensors and local OLED displays. A third ESP32 operates as the dedicated MQTT broker, replacing the Raspberry Pi with lecturer approval reported by the project team. Sensor nodes independently process motion and publish telemetry, status and possible fall alerts. A Python workstation subscribes to the broker, validates and stores messages in SQLite, and visualizes both nodes through Streamlit. The evaluation protocol addresses sensing accuracy, false alarms, communication latency and recovery. Final quantitative results and commissioning evidence are pending and must be inserted before submission. The prototype is educational and is not a certified medical or emergency monitoring device.

#### Introduction and problem statement
Standalone motion sensors can provide local feedback but may not provide centralized visibility or event history. Networked monitoring introduces communication loss, false alerts and security challenges. The project therefore combines edge-side detection with centralized MQTT message routing and monitoring, while retaining local operation during connectivity loss.

###### Objectives
•	Acquire calibrated acceleration and rotation at a measured sampling rate.
•	Implement a temporal detector that evaluates impact, rotation and subsequent inactivity.
•	Provide local OLED feedback and publish telemetry, possible fall events and status.
•	Authenticate clients and route messages through the approved ESP32 broker.
•	Store and visualize both nodes with a timestamped history and deduplication.
•	Evaluate detection performance, delivery, latency and network recovery using labeled fixture trials.

###### Scope
Both ESP32 sensing nodes are publisher-only; the dashboard is the subscriber. Peer-to-peer OLED alerts are not part of the baseline. The project does not claim clinical accuracy or guaranteed emergency notification.

###### System Architecture
<img width="2168" height="2104" alt="image" src="https://github.com/user-attachments/assets/1ba7a72d-1b93-4f5c-8521-a17c3a45de29" />

> The MPU6050 and SSD1306 share the I2C bus (GPIO 8 SDA, GPIO 9 SCL) on each client. The broker hosts the FallMonitor network at 192.168.4.1:1883. The workstation runs the independent Paho subscriber and Streamlit UI.

##### Fall Detection Method
Acceleration magnitude is calculated as the square root of the sum of squared acceleration axes, expressed in g. Rotation magnitude is calculated similarly in degrees per second. The initial algorithm starts verification when acceleration exceeds 2.5 g, observes peak rotation and requires inactivity in a 1.5-second verification window before declaring a possible fall. The OLED displays the local state and MQTT connectivity. The initial thresholds must be tuned on separate trials and frozen before evaluation.


