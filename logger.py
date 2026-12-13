import serial
import time

node = input("Device ID: ")
port = input("COM port: ")

with serial.Serial(port, 115200, timeout=1) as device:

    with open(f"{node}_raw.txt", "a") as file:

        print("Recording sensor data...")

        while True:

            line = device.readline().decode(
                errors="replace"
            ).strip()

            if line:

                record = f"{time.time()},{line}"

                print(record)

                file.write(record + "\n")
                file.flush()