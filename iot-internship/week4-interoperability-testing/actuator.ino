// Week 4 - ACTUATOR NODE (LED = cooling fan)
// Author: Debalina Patra, ETCE 2nd Year
#include <WiFi.h>
#include <PubSubClient.h>
#define LED_PIN   2
#define DELAY_MIN 0      // simulated slow device (ms)
#define DELAY_MAX 0
WiFiClient wc;
PubSubClient mqtt(wc);
int executed = 0;

// Runs when a command arrives on debalina/week4/edge/cmd
void callback(char* topic, byte* payload, unsigned int len) {
  String s = "";
  for (unsigned int i = 0; i < len; i++) s += (char)payload[i];
  int p  = s.indexOf("\"seq\":");
  int fp = s.indexOf("\"fan\":\"");
  if (p < 0 || fp < 0) { Serial.println("Bad command: " + s); return; }   // reject wrong format
  int seq = s.substring(p + 6).toInt();
  bool on = s.substring(fp + 7).startsWith("ON");
  delay(random(DELAY_MIN, DELAY_MAX + 1));       // simulated slow actuator
  digitalWrite(LED_PIN, on);                      // switch the fan (LED)
  executed++;
  // Report the new fan state back
  String st = "{\"seq\":" + String(seq) + ",\"fan\":\"" + (on ? "ON" : "OFF") + "\"}";
  mqtt.publish("debalina/week4/actuator/status", st.c_str());
  Serial.printf("Command seq=%d fan=%s executed (total %d)\n", seq, on ? "ON" : "OFF", executed);
}

void connectMQTT() {
  while (!mqtt.connected()) {
    if (mqtt.connect("debalina_w4_actuator")) {
      mqtt.subscribe("debalina/week4/edge/cmd");
      Serial.println("Actuator connected, subscribed to commands");
    } else delay(2000);
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  WiFi.begin("Wokwi-GUEST", "");
  while (WiFi.status() != WL_CONNECTED) delay(500);
  mqtt.setServer("broker.hivemq.com", 1883);
  mqtt.setCallback(callback);
  mqtt.setKeepAlive(120);
  connectMQTT();
}

void loop() {
  if (!mqtt.connected()) connectMQTT();   // reconnect if the connection is lost
  mqtt.loop();
}
