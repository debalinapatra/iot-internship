// Week 3 - IoT Communication Protocol Simulation (MQTT)
// SENSOR NODE: sends data, waits for ACK, retries on failure
// Author: Debalina Patra, ETCE 2nd Year
//
// Change only these settings for each node:
//   Node 1: NODE_ID 1, LOSS_PERCENT 0,  DELAY 0/0     (normal network)
//   Node 2: NODE_ID 2, LOSS_PERCENT 30, DELAY 0/0     (packet loss)
//   Node 3: NODE_ID 3, LOSS_PERCENT 0,  DELAY 300/800 (network delay)

#include <WiFi.h>
#include <PubSubClient.h>

#define NODE_ID      1     // 1, 2 or 3
#define LOSS_PERCENT 0     // simulated packet loss (%)
#define DELAY_MIN    0     // simulated extra delay, minimum (ms)
#define DELAY_MAX    0     // simulated extra delay, maximum (ms)
#define MAX_RETRY    2     // resend attempts if no ACK
#define ACK_TIMEOUT  3000  // time to wait for ACK (ms)

WiFiClient wc;
PubSubClient mqtt(wc);
String dataTopic = "debalina/week3/node" + String(NODE_ID) + "/data";
String ackTopic  = "debalina/week3/node" + String(NODE_ID) + "/ack";
String clientId  = "debalina_w3_node" + String(NODE_ID);

// Each node sends a different kind of sensor value
const char* kind[] = {"temp", "hum", "level"};
int lo[] = {20, 30, 0};
int hi[] = {40, 80, 100};

volatile int ackSeq = -1;             // sequence number of the last ACK
volatile unsigned long ackTime = 0;   // time the ACK arrived
unsigned long totalLat = 0;           // sum of latencies of delivered messages
int seq = 0, delivered = 0, failed = 0, retries = 0;

// Runs when an ACK arrives on this node's ack topic
void callback(char* topic, byte* payload, unsigned int len) {
  String s = "";
  for (unsigned int i = 0; i < len; i++) s += (char)payload[i];
  int p = s.indexOf("\"seq\":");
  if (p >= 0) { ackSeq = s.substring(p + 6).toInt(); ackTime = millis(); }
}

// Error handling: reconnect to the broker, waiting longer after each failure
void connectMQTT() {
  int tries = 0;
  while (!mqtt.connected()) {
    if (mqtt.connect(clientId.c_str())) {
      mqtt.subscribe(ackTopic.c_str());
      Serial.println("MQTT connected");
    } else {
      tries++;
      Serial.printf("MQTT failed rc=%d, retry %d\n", mqtt.state(), tries);
      delay(1000 * min(tries, 5));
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
  mqtt.setKeepAlive(120);
  randomSeed(NODE_ID * 1234);
  connectMQTT();
}

void loop() {
  seq++;
  int k = NODE_ID - 1;
  int value = random(lo[k], hi[k] + 1);     // simulated sensor reading
  bool ok = false;
  unsigned long latency = 0;
  unsigned long msgStart = millis();        // latency counted from first attempt

  for (int attempt = 0; attempt <= MAX_RETRY && !ok; attempt++) {
    if (attempt > 0) { retries++; Serial.println("Retry..."); }
    if (!mqtt.connected()) connectMQTT();

    delay(random(DELAY_MIN, DELAY_MAX + 1));   // simulated network delay

    String msg = "{\"node\":" + String(NODE_ID) + ",\"seq\":" + String(seq) +
                 ",\"" + kind[k] + "\":" + String(value) + "}";
    ackSeq = -1;

    if (random(100) >= LOSS_PERCENT) {         // simulated packet loss
      mqtt.publish(dataTopic.c_str(), msg.c_str());
      Serial.println("Published: " + msg);
    } else {
      Serial.println("Packet lost (simulated)");
    }

    // Wait for the ACK until the timeout
    unsigned long start = millis();
    while (millis() - start < ACK_TIMEOUT && ackSeq != seq) {
      mqtt.loop();
      delay(10);
    }
    if (ackSeq == seq) {
      ok = true;
      latency = ackTime - msgStart;
      totalLat += latency;
      delivered++;
    }
  }
  if (!ok) failed++;     // all attempts used, message not delivered

  // Statistics line: sent, delivered, failed, retries, average latency
  Serial.printf("Node%d seq=%d %s=%d latency=%lums | sent=%d ok=%d failed=%d retries=%d avg=%lums\n",
    NODE_ID, seq, kind[k], value, latency, seq, delivered, failed, retries,
    delivered ? totalLat / delivered : 0);
  delay(2000);           // one message every 2 seconds
}
