// Week 4 - EDGE UNIT: validates data, converts formats, decides fan ON/OFF
// Author: Debalina Patra, ETCE 2nd Year
#include <WiFi.h>
#include <PubSubClient.h>
#define NORMALIZE 0     // 0 = standard format only, 1 = also convert vendor format
WiFiClient wc;
PubSubClient mqtt(wc);
bool fanOn = false;
int received = 0, forwarded = 0, rejected = 0;

// Finds a number after "key": in a JSON text. ok = false if the key is missing.
float findNum(const String& s, const char* key, bool& ok) {
  String k = String("\"") + key + "\":";
  int p = s.indexOf(k);
  if (p < 0) { ok = false; return 0; }
  ok = true;
  return s.substring(p + k.length()).toFloat();
}

void callback(char* topic, byte* payload, unsigned int len) {
  String s = "";
  for (unsigned int i = 0; i < len; i++) s += (char)payload[i];
  received++;
  bool okT = false, okS = false;
  float tempC = findNum(s, "temp", okT);
  int seq = (int)findNum(s, "seq", okS);
#if NORMALIZE
  if (!okT) {                                   // try the vendor format
    float f = findNum(s, "temperature_f", okT);
    seq = (int)findNum(s, "n", okS);
    if (okT) { tempC = (f - 32.0) * 5.0 / 9.0; Serial.printf("Converted %.1f F -> %.1f C\n", f, tempC); }
  }
#endif
  if (!okT || !okS) {                           // unknown format: reject and raise an alert
    rejected++;
    Serial.println("REJECTED: unknown data format -> " + s);
    mqtt.publish("debalina/week4/edge/alert", "{\"error\":\"FORMAT_MISMATCH\"}");
    return;
  }
  if (tempC > 30) fanOn = true;                 // fan ON above 30 C
  else if (tempC < 28) fanOn = false;           // fan OFF below 28 C (prevents rapid switching)
  String cmd = "{\"seq\":" + String(seq) + ",\"fan\":\"" + (fanOn ? "ON" : "OFF") + "\"}";
  mqtt.publish("debalina/week4/edge/cmd", cmd.c_str());
  forwarded++;
  Serial.printf("seq=%d temp=%.1fC -> fan %s | received=%d forwarded=%d rejected=%d\n",
                seq, tempC, fanOn ? "ON" : "OFF", received, forwarded, rejected);
}

void connectMQTT() {
  while (!mqtt.connected()) {
    if (mqtt.connect("debalina_w4_edge")) {
      mqtt.subscribe("debalina/week4/sensor/data");
      Serial.println("Edge connected, subscribed to sensor data");
    } else delay(2000);
  }
}

void setup() {
  Serial.begin(115200);
  WiFi.begin("Wokwi-GUEST", "");
  while (WiFi.status() != WL_CONNECTED) delay(500);
  mqtt.setServer("broker.hivemq.com", 1883);
  mqtt.setCallback(callback);
  mqtt.setKeepAlive(120);
  connectMQTT();
}

void loop() {
  if (!mqtt.connected()) connectMQTT();
  mqtt.loop();
}
