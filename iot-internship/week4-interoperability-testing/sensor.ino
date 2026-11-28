// Week 4 - SENSOR NODE (DHT22)
// Author: Debalina Patra, ETCE 2nd Year
#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>
#define FORMAT_V   1      // 1 = standard JSON (Celsius), 2 = vendor format (Fahrenheit)
#define TIMEOUT_MS 3000   // max wait for the actuator status
DHT dht(15, DHT22);
WiFiClient wc;
PubSubClient mqtt(wc);
int seq = 0, waitingSeq = -1, okCount = 0, timeoutCount = 0;
unsigned long sentAt = 0, totalLat = 0, lastLat = 0;

// Runs when the actuator status arrives
void callback(char* topic, byte* payload, unsigned int len) {
  String s = "";
  for (unsigned int i = 0; i < len; i++) s += (char)payload[i];
  int p = s.indexOf("\"seq\":");
  if (p < 0) return;
  if (s.substring(p + 6).toInt() == waitingSeq) {   // status for the message we sent
    lastLat = millis() - sentAt;                     // end-to-end latency
    totalLat += lastLat;
    okCount++;
    waitingSeq = -1;
    Serial.println("Status: " + s);
  }
}

void connectMQTT() {
  while (!mqtt.connected()) {
    if (mqtt.connect("debalina_w4_sensor")) {
      mqtt.subscribe("debalina/week4/actuator/status");
      Serial.println("Sensor connected");
    } else delay(2000);
  }
}

void setup() {
  Serial.begin(115200);
  dht.begin();
  WiFi.begin("Wokwi-GUEST", "");
  while (WiFi.status() != WL_CONNECTED) delay(500);
  mqtt.setServer("broker.hivemq.com", 1883);
  mqtt.setCallback(callback);
  mqtt.setKeepAlive(120);
  connectMQTT();
}

void loop() {
  if (!mqtt.connected()) connectMQTT();
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (isnan(t) || isnan(h)) { Serial.println("Sensor error"); delay(2000); return; }
  seq++;
  String msg;
#if FORMAT_V == 1
  // Standard format (Celsius)
  msg = "{\"dev\":\"S1\",\"seq\":" + String(seq) + ",\"temp\":" + String(t, 1) + ",\"hum\":" + String(h, 1) + "}";
#else
  // Vendor format (Fahrenheit, different field names)
  msg = "{\"device\":\"S1\",\"n\":" + String(seq) + ",\"temperature_f\":" + String(t * 9.0 / 5.0 + 32.0, 1) + ",\"humidity\":" + String(h, 1) + "}";
#endif
  waitingSeq = seq;
  sentAt = millis();
  lastLat = 0;
  mqtt.publish("debalina/week4/sensor/data", msg.c_str());
  Serial.println("Sent: " + msg);
  // Wait for the actuator status until the timeout
  while (waitingSeq == seq && millis() - sentAt < TIMEOUT_MS) { mqtt.loop(); delay(10); }
  if (waitingSeq == seq) { timeoutCount++; Serial.println("TIMEOUT: no response from actuator"); waitingSeq = -1; }
  Serial.printf("seq=%d ok=%d timeout=%d last=%lums avg=%lums\n",
                seq, okCount, timeoutCount, lastLat, okCount ? totalLat / okCount : 0);
  delay(2000);
}
