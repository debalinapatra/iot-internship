[README.md](https://github.com/user-attachments/files/35543347/README.md)
# IoT Internship Project: Factory Machine Monitoring

**Author:** Debalina Patra
**Branch:** Diploma in Electronics & Telecommunication Engineering (ETCE), 2nd Year
**College:** Women's Polytechnic, Chandernagar
**Internship:** Yuva Intern (Weeks 1 to 4)

This repository contains the simulation code and reports for a Factory Machine Monitoring System built with ESP32 boards in the Wokwi online simulator. Data is sent with MQTT through the public broker `broker.hivemq.com`.

## Contents

| Folder | Task | Files |
|---|---|---|
| `week2-sensor-integration` | Sensor integration and data acquisition | `sensor_node.ino`, report (.docx) |
| `week3-protocol-simulation` | Simulating IoT communication protocols (MQTT) | `node.ino`, `responder.ino`, report (.docx) |
| `week4-interoperability-testing` | Device integration and interoperability testing | `sensor.ino`, `edge.ino`, `actuator.ino`, report (.docx) |

Week 1 (Designing a Scalable IoT Architecture) is a design report with a Wokwi simulation of one sensor node publishing to MQTT.

## Week 2: Sensor integration

- Sensors: DHT22 (temperature and humidity), PIR (motion), potentiometer (tank level).
- The ESP32 reads the sensors every 2 s, filters the temperature with a moving average of 5 readings, checks the alarm (temperature above 40 °C or level below 20 %), and publishes one JSON message.
- MQTT topic: `debalina/factory/machine1/data`.
- Wokwi pins: DHT22 on GPIO15, PIR on GPIO27, potentiometer on GPIO34, alarm LED on GPIO2.

## Week 3: Protocol simulation

- Three nodes and one responder (acting as the central unit) run at the same time.
- `node.ino` is the same program for all nodes. Only the settings at the top change:

| Node | NODE_ID | LOSS_PERCENT | DELAY_MIN / DELAY_MAX | Purpose |
|---|---|---|---|---|
| Node 1 | 1 | 0 | 0 / 0 | Normal network |
| Node 2 | 2 | 30 | 0 / 0 | Packet loss |
| Node 3 | 3 | 0 | 300 / 800 | Network delay |

- The node sends data, waits for an acknowledgement from the responder, and retries up to 2 times. It reconnects if the broker connection is lost.
- Topics: `debalina/week3/nodeX/data` and `debalina/week3/nodeX/ack`.
- Start the responder first, then the nodes.

## Week 4: Device integration and interoperability

- Use case: monitoring a factory room with automatic cooling.
- `sensor.ino` (DHT22) publishes temperature and humidity. `edge.ino` checks the data, converts formats if needed, and decides the fan state (ON above 30 °C, OFF below 28 °C). `actuator.ino` switches the fan (an LED in the simulation) and reports its status.
- Topics: `debalina/week4/sensor/data`, `debalina/week4/edge/cmd`, `debalina/week4/actuator/status`, `debalina/week4/edge/alert`.
- Test settings:
  - `FORMAT_V` in `sensor.ino`: 1 = standard format (Celsius), 2 = vendor format (Fahrenheit).
  - `NORMALIZE` in `edge.ino`: 0 = off, 1 = convert the vendor format.
  - `DELAY_MIN` / `DELAY_MAX` in `actuator.ino`: simulated slow actuator.
- Start order: actuator, then edge, then sensor.

## How to run

1. Open https://wokwi.com and start a new **ESP32** project.
2. In **Library Manager**, add `PubSubClient` (and `DHT sensor library` for the DHT22 projects).
3. Paste the `.ino` file into `sketch.ino`. Add the parts that the code uses (DHT22, PIR, potentiometer, LED) and wire them to the pins listed above.
4. Press **Play**. Open the HiveMQ web client and subscribe to the topic (for example `debalina/week4/#`) to see the messages.

## Notes

- The public broker and port 1883 are used only for testing and are not encrypted. A real system should use a private broker with TLS (port 8883) and a user name and password.
- All results come from simulation. Timing values depend on the speed of the Wokwi simulation in the browser.
