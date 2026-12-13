import json
import time
import math
import sqlite3

from getpass import getpass

import paho.mqtt.client as mqtt

BROKER = "192.168.4.1"
PORT = 1883

db = sqlite3.connect("fall_monitor.db")

db.execute("PRAGMA journal_mode=WAL")

db.execute("""
CREATE TABLE IF NOT EXISTS records (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    received REAL,
    device TEXT,
    kind TEXT,
    state TEXT,
    accel REAL,
    gyro REAL,
    event_id TEXT,
    payload TEXT
)
""")

db.execute("""
CREATE UNIQUE INDEX IF NOT EXISTS unique_event
ON records(event_id)
WHERE kind = 'event'
""")

db.commit()


def valid_number(value):

    if isinstance(value, bool):
        raise ValueError("Invalid number")

    number = float(value)

    if not math.isfinite(number):
        raise ValueError("Invalid number")

    return number


def on_connect(client, userdata, flags,
               reason_code, properties):

    if reason_code.is_failure:
        print("Connection failed:", reason_code)
        return

    print("Connected to ESP32 broker")

    client.subscribe("iot/fall/#", qos=0)


def on_message(client, userdata, msg):

    try:

        parts = msg.topic.split("/")

        if len(parts) != 4:
            return

        if parts[:2] != ["iot", "fall"]:
            return

        device = parts[2]
        kind = parts[3]

        if device not in ["node01", "node02"]:
            return

        data = json.loads(msg.payload.decode())

        if not isinstance(data, dict):
            raise ValueError("Invalid JSON")

        if data.get("schema_version") != 1:
            raise ValueError("Invalid schema")

        if data.get("device_id") != device:
            raise ValueError("Invalid device ID")

        state = data["state"]

        accel = None
        gyro = None
        event_id = None

        if kind == "telemetry":

            accel = valid_number(data["accel_g"])
            gyro = valid_number(data["gyro_dps"])

            if state not in [
                "NORMAL", "VERIFY", "POSSIBLE_FALL"
            ]:
                raise ValueError("Invalid state")

        elif kind == "event":

            event_id = data["event_id"]

            if not isinstance(event_id, str):
                raise ValueError("Invalid event ID")

            if not event_id.startswith(device + "-"):
                raise ValueError("Invalid event source")

            if state != "POSSIBLE_FALL":
                raise ValueError("Invalid event state")

            accel = valid_number(data["accel_peak_g"])
            gyro = valid_number(data["gyro_peak_dps"])

        elif kind == "status":

            if state not in ["ONLINE", "OFFLINE"]:
                raise ValueError("Invalid status")

        else:
            return

        result = db.execute("""
        INSERT OR IGNORE INTO records
        (received, device, kind, state,
         accel, gyro, event_id, payload)
        VALUES (?, ?, ?, ?, ?, ?, ?, ?)
        """, (
            time.time(),
            device,
            kind,
            state,
            accel,
            gyro,
            event_id,
            msg.payload.decode()
        ))

        db.commit()

        if result.rowcount:
            print(device, kind, state, accel, event_id)

        else:
            print("Duplicate event ignored:", event_id)

    except (ValueError, KeyError, TypeError) as error:

        print("Invalid message:", error)


client = mqtt.Client(
    mqtt.CallbackAPIVersion.VERSION2,
    client_id="windows-dashboard"
)

password = getpass("Dashboard MQTT password: ")

client.username_pw_set("dashboard", password)

client.on_connect = on_connect
client.on_message = on_message

client.reconnect_delay_set(1, 30)
client.connect_async(BROKER, PORT, 30)

try:
    client.loop_forever(
        retry_first_connection=True
    )

except KeyboardInterrupt:
    client.disconnect()

finally:
    db.close()