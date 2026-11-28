// Week 3 - IoT Communication Protocol Simulation (MQTT)
// RESPONDER (central unit): receives data from the nodes and sends an ACK
// Author: Debalina Patra, ETCE 2nd Year

#include <WiFi.h>
#include <PubSubClient.h>

WiFiClient wc;
PubSubClient mqtt(wc);
int received = 0;   // total messages received

// Runs every time a message arrives on debalina/week3/+/data
void callback(char* topic, byte* payload, unsigned int len) {
  String msg = "";
  for (unsigned int i = 0; i < len; i++) msg += (char)payload[i];

  // Error handling: reject messages that are not in the expected format
  int nodePos = msg.indexOf("\"node\":");
  int seqPos  = msg.indexOf("\"seq\":");
  if (nodePos < 0 || seqPos < 0) {
    Serial.println("Invalid message");
    return;
  }

  int node = msg.substring(nodePos + 7).toInt();   // which node sent it
  int seq  = msg.substring(seqPos + 6).toInt();    // message number
  received++;

  // Send an acknowledgement back on the node's own ack topic
  String ackTopic = "debalina/week3/node" + String(node) + "/ack";
  String ack = "{\"seq\":" + String(seq) + "}";
  mqtt.publish(ackTopic.c_str(), ack.c_str());
  Serial.printf("Received node%d seq=%d -> ACK sent (total %d)\n", node, seq, received);
}

// Connect to the broker, retry until successful
void connectMQTT() {
  while (!mqtt.connected()) {
    Serial.println("Connecting to MQTT...");
    if (mqtt.connect("debalina_w3_responder")) {
      Serial.println("Responder connected");
      mqtt.subscribe("debalina/week3/+/data");     // + = any node
      Serial.println("Subscribed to: debalina/week3/+/data");
    } else {
      delay(2000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  WiFi.begin("Wokwi-GUEST", "");
  while (WiFi.status() != WL_CONNECTED) delay(500);
  Serial.println("WiFi connected");
  mqtt.setServer("broker.hivemq.com", 1883);
  mqtt.setCallback(callback);
  mqtt.setKeepAlive(120);        // long keep-alive: avoids drops when simulation runs slowly
  connectMQTT();
}

void loop() {
  if (!mqtt.connected()) connectMQTT();   // reconnect if connection is lost
  mqtt.loop();
}
