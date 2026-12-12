[README.md](https://github.com/user-attachments/files/36262958/README.md)
# IoT Internship Project: Factory Machine Monitoring

**Author:** Debalina Patra
**Branch:** Diploma in Electronics & Telecommunication Engineering (ETCE), 2nd Year
**College:** Women's Polytechnic, Chandernagar
**Internship:** Yuva Intern (Weeks 1 to 6)

This repository contains the simulation code and reports for a Factory Machine Monitoring System built with ESP32 boards in the Wokwi online simulator. In Weeks 1 to 4 data is sent with MQTT through the public broker `broker.hivemq.com`. Week 5 adds a security assessment of the system, and Week 6 optimizes the whole system.

## Contents

| Folder | Task | Files |
|---|---|---|
| `week2-sensor-integration` | Sensor integration and data acquisition | `sensor_node.ino`, report (.docx) |
| `week3-protocol-simulation` | Simulating IoT communication protocols (MQTT) | `node.ino`, `responder.ino`, report (.docx) |
| `week4-interoperability-testing` | Device integration and interoperability testing | `sensor.ino`, `edge.ino`, `actuator.ino`, report (.docx) |
| `week5-security-assessment` | IoT security implementation and vulnerability assessment | `security_sim.ino`, report (.docx), `screenshots/` |
| `week6-optimization` | System optimization and final project synthesis | `optimization_sim.py`, `make_charts.py`, `results.csv`, `sim_output.txt`, report (.docx) |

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

## Week 5: Security implementation and vulnerability assessment

- One ESP32 program (`security_sim.ino`) contains a real sensor, a gateway and a simulated attacker. No real network traffic is created and no real system is attacked. No extra parts, wiring or MQTT broker are needed.
- Six attacks are simulated: unauthorized access, data breach (sniffing), tampering, replay, segmentation bypass and DDoS flood.
- The setting `SECURITY` at the top of the file selects the run: `0` = no protection (all attacks succeed), `1` = all protections on (all attacks are blocked).
- Security measures (when `SECURITY = 1`): HMAC-SHA256 authentication, AES-128-CBC encryption (encrypt-then-MAC), sequence-number replay protection, zone-based access control list, rate limiting with blocking, and detection counters with alerts.
- Libraries: only `mbedtls/md.h` and `mbedtls/aes.h`, which are built into the ESP32 Arduino core in Wokwi. No library needs to be added.
- Expected result of the protected run: `auth=2 replay=1 acl=1 rate-limit drops=2495 blocked sources=1`, and 5 of 5 real messages delivered during the flood.
- `screenshots/` has the Wokwi output of both runs.
- Run it twice: first with `SECURITY 0`, then change to `SECURITY 1`, and compare the Serial Monitor output.

## Week 6: System optimization and final project synthesis

- `optimization_sim.py` is a discrete-event simulation (Python) that compares the factory monitoring system **before** and **after** optimization.
- Before: every reading uses the broker three times (data, command, status), fixed 3 s retry, every reading is sent, radio always on.
- After: report by exception, an area gateway (one per 20 machines) with local fan control and 1 s batching, retry with exponential back-off, store and forward during outages, low-power settings.
- Tests: load (20 to 200 nodes), packet loss (5, 15, 30 %), 10 s broker outage, and an ablation test that removes one optimization at a time.
- Run it: `python3 optimization_sim.py` (writes `results.csv`, about 5 seconds), then `python3 make_charts.py` for the charts used in the report. No extra Python packages are needed except `matplotlib` for the charts.
- `sim_output.txt` is the console output of the run used in the report.

## How to run

1. Open https://wokwi.com and start a new **ESP32** project.
2. In **Library Manager**, add `PubSubClient` (and `DHT sensor library` for the DHT22 projects). Week 5 needs no library.
3. Paste the `.ino` file into `sketch.ino`. Add the parts that the code uses (DHT22, PIR, potentiometer, LED) and wire them to the pins listed above. (Week 5 needs no extra parts.)
4. Press **Play**. Open the HiveMQ web client and subscribe to the topic (for example `debalina/week4/#`) to see the messages.

## Notes

- The public broker and port 1883 are used only for testing and are not encrypted. A real system should use a private broker with TLS (port 8883) and a user name and password.
- Week 5 uses fixed keys written in the code for the simulation only. A real device needs protected key storage.
- All results come from simulation. Timing values depend on the speed of the Wokwi simulation in the browser.
- Week 6 results come from a model with assumed parameters (delays, broker speed, ESP32 current), so the comparison before and after is the useful result, not the exact numbers. The optimizations have not been tested on real hardware.
