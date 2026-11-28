// Week 2 - Sensor Integration and Data Acquisition Strategy
// Factory Machine Monitoring Node (ESP32, simulated in Wokwi)
// Author: Debalina Patra, ETCE 2nd Year, Women's Polytechnic, Chandernagar
//
// Sensors : DHT22 (temperature + humidity), PIR (motion),
//           potentiometer (tank level, 0-100 %)
// Output  : Alarm LED + JSON message sent by MQTT

#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>

// ---------- Pin settings ----------
#define DHT_PIN 15        // DHT22 data pin
#define DHT_TYPE DHT22    // sensor type
#define PIR_PIN 27        // PIR motion sensor output
#define POT_PIN 34        // potentiometer = tank level (analog input)
#define LED_PIN 2         // alarm LED

DHT dht(DHT_PIN, DHT_TYPE);

WiFiClient wc;
PubSubClient mqtt(wc);

// ---------- Moving average filter (last 5 temperature readings) ----------
float buf[5] = {0};   // stores the last 5 readings
int idx = 0;          // position in the buffer
int cnt = 0;          // number of readings stored so far

void setup() {
  Serial.begin(115200);

  dht.begin();

  pinMode(LED_PIN, OUTPUT);
  pinMode(PIR_PIN, INPUT);

  // Connect to the virtual Wi-Fi network of Wokwi
  WiFi.begin("Wokwi-GUEST", "");

  Serial.println("Connecting to WiFi...");

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
  }

  Serial.println("WiFi Connected!");

  // Set the public MQTT broker (central unit)
  mqtt.setServer("broker.hivemq.com", 1883);
}

void loop() {

  // Reconnect to the broker if the connection is lost
  if (!mqtt.connected()) {
    mqtt.connect("debalina_week2");
  }

  // 1. READ the sensors
  float t = dht.readTemperature();
  float h = dht.readHumidity();

  int motion = digitalRead(PIR_PIN);

  // Convert the analog value (0-4095) to tank level in percent
  int level = map(
    analogRead(POT_PIN),
    0,
    4095,
    0,
    100
  );

  // 2. VALIDATE: skip this cycle if the DHT22 gives a wrong reading
  if (isnan(t) || isnan(h)) {
    Serial.println("Sensor error");
    delay(2000);
    return;
  }

  // 3. FILTER: moving average of the last 5 temperature readings
  buf[idx] = t;
  idx = (idx + 1) % 5;

  if (cnt < 5) {
    cnt++;
  }

  float sum = 0;

  for (int i = 0; i < cnt; i++) {
    sum += buf[i];
  }

  float avg = sum / cnt;

  // 4. CHECK ALARM: temperature above 40 C or tank level below 20 %
  bool alarm = (avg > 40 || level < 20);

  digitalWrite(LED_PIN, alarm);

  // 5. PACK all values into one JSON message
  String msg = "{\"temp\":" + String(avg, 1) +
               ",\"hum\":" + String(h, 1) +
               ",\"motion\":" + String(motion) +
               ",\"level\":" + String(level) +
               ",\"alarm\":" + String(alarm ? "true" : "false") + "}";

  // 6. SEND by MQTT (only if connected to the broker)
  if (mqtt.connected()) {
    mqtt.publish(
      "debalina/factory/machine1/data",
      msg.c_str()
    );
  }

  // Show the message on the serial monitor
  Serial.println(msg);

  mqtt.loop();

  delay(2000);   // sampling every 2 seconds
}
