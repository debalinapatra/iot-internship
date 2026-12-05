// Week 5 - IoT Security Implementation and Vulnerability Assessment
// Simulation on ESP32 (Wokwi). Everything runs inside the ESP32:
// a legitimate sensor, a gateway and a simulated attacker.
// No real network traffic is attacked or generated.
// Author: Debalina Patra, ETCE 2nd Year
//
// Set SECURITY to 0 (no protection) or 1 (protection ON), then run.
//
// Security measures (when SECURITY = 1):
//   1. Network segmentation : guest zone cannot send to the control zone (ACL)
//   2. Authentication       : HMAC-SHA256 on every frame (shared secret key)
//   3. Encryption           : AES-128-CBC for the payload
//   4. Replay protection    : sequence number must always increase
//   5. DDoS protection      : rate limit per source + blocking of the attacker
//   6. Detection            : counters and alerts (simple IDS)

#include <mbedtls/md.h>
#include <mbedtls/aes.h>

#define SECURITY 0        // <<< change to 1 for the secured run

// ---------- Keys (for simulation only; real devices need secure key storage) ----------
const char* HMAC_KEY = "IoT-Week5-DebalinaKey-2026!!!!!!!";   // 32 characters
const char* AES_KEY  = "Week5AES-Key-128";                    // 16 characters

// ---------- Network zones ----------
#define ZONE_SENSOR 0     // trusted sensor network
#define ZONE_GUEST  1     // untrusted guest network

// ---------- Frame sent over the network ----------
struct Frame {
  char id[8];             // sender name
  uint32_t seq;           // sequence number
  char body[100];         // payload (plain text, or encrypted hex when SECURITY=1)
  char mac[20];           // authentication code (hex), empty when SECURITY=0
  int zone;               // network zone of the sender
};

// ---------- Gateway state and detection counters ----------
uint32_t lastSeq = 0;     // last accepted sequence number
uint32_t legitSeq = 0;    // sequence counter of the real sensor
int idsAuth = 0, idsReplay = 0, idsAcl = 0, idsRate = 0, idsBlocked = 0;
bool attackWorked[8];     // result of each scenario
Frame captured;           // last legitimate frame (what an attacker can sniff)

// ---------- Helper functions ----------
void toHex(const uint8_t* in, int n, char* out) {
  const char* h = "0123456789abcdef";
  for (int i = 0; i < n; i++) { out[2 * i] = h[in[i] >> 4]; out[2 * i + 1] = h[in[i] & 15]; }
  out[2 * n] = 0;
}

int fromHex(const char* hex, uint8_t* out, int maxLen) {
  int n = strlen(hex) / 2;
  if (n > maxLen) return -1;
  for (int i = 0; i < n; i++) {
    unsigned v;
    if (sscanf(hex + 2 * i, "%2x", &v) != 1) return -1;
    out[i] = (uint8_t)v;
  }
  return n;
}

// HMAC-SHA256 over "id|seq|body", first 8 bytes written as hex (16 characters)
void computeMac(const char* id, uint32_t seq, const char* body, char* out) {
  char data[160];
  snprintf(data, sizeof(data), "%s|%u|%s", id, (unsigned)seq, body);
  uint8_t full[32];
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
                  (const uint8_t*)HMAC_KEY, strlen(HMAC_KEY),
                  (const uint8_t*)data, strlen(data), full);
  toHex(full, 8, out);
}

// The IV is built from the sequence number (simple demo; real systems send a random IV)
void makeIv(uint32_t seq, uint8_t* iv) {
  memset(iv, 0xA5, 16);
  memcpy(iv, &seq, 4);
}

// AES-128-CBC encryption of the payload, result as hex text
void encryptPayload(const char* plain, uint32_t seq, char* outHex) {
  uint8_t buf[32];
  int len = strlen(plain);
  int padded = ((len / 16) + 1) * 16;
  uint8_t pad = padded - len;
  memset(buf, pad, sizeof(buf));
  memcpy(buf, plain, len);
  uint8_t iv[16]; makeIv(seq, iv);
  uint8_t enc[32];
  mbedtls_aes_context ctx;
  mbedtls_aes_init(&ctx);
  mbedtls_aes_setkey_enc(&ctx, (const uint8_t*)AES_KEY, 128);
  mbedtls_aes_crypt_cbc(&ctx, MBEDTLS_AES_ENCRYPT, padded, iv, buf, enc);
  mbedtls_aes_free(&ctx);
  toHex(enc, padded, outHex);
}

bool decryptPayload(const char* hex, uint32_t seq, char* plain) {
  uint8_t enc[48], dec[48];
  int n = fromHex(hex, enc, sizeof(enc));
  if (n <= 0 || n % 16 != 0) return false;
  uint8_t iv[16]; makeIv(seq, iv);
  mbedtls_aes_context ctx;
  mbedtls_aes_init(&ctx);
  mbedtls_aes_setkey_dec(&ctx, (const uint8_t*)AES_KEY, 128);
  mbedtls_aes_crypt_cbc(&ctx, MBEDTLS_AES_DECRYPT, n, iv, enc, dec);
  mbedtls_aes_free(&ctx);
  uint8_t pad = dec[n - 1];
  if (pad < 1 || pad > 16) return false;
  memcpy(plain, dec, n - pad);
  plain[n - pad] = 0;
  return true;
}

// Frame built by the real sensor (it knows the keys)
Frame makeLegitFrame(const char* payload) {
  Frame f;
  memset(&f, 0, sizeof(f));
  strcpy(f.id, "S1");
  f.seq = ++legitSeq;
  f.zone = ZONE_SENSOR;
  if (SECURITY) {
    encryptPayload(payload, f.seq, f.body);
    computeMac(f.id, f.seq, f.body, f.mac);
  } else {
    strncpy(f.body, payload, sizeof(f.body) - 1);
  }
  return f;
}

// Frame built by the attacker (no keys: plain text and a guessed code)
Frame makeAttackerFrame(const char* payload, uint32_t seq, int zone) {
  Frame f;
  memset(&f, 0, sizeof(f));
  strcpy(f.id, "S1");               // pretends to be sensor S1
  f.seq = seq;
  f.zone = zone;
  strncpy(f.body, payload, sizeof(f.body) - 1);
  if (SECURITY) strcpy(f.mac, "0123456789abcdef");   // guessed code
  return f;
}

// ---------- The gateway: decides to accept or reject a frame ----------
bool gatewayReceive(const Frame& f, char* payloadOut, const char** reason) {
  if (SECURITY) {
    // 1. Segmentation (access control list)
    if (f.zone != ZONE_SENSOR) { idsAcl++; *reason = "ACL: guest zone not allowed"; return false; }
    // 2. Authentication
    char expected[20];
    computeMac(f.id, f.seq, f.body, expected);
    if (strcmp(expected, f.mac) != 0) { idsAuth++; *reason = "HMAC mismatch (not authentic)"; return false; }
    // 3. Replay protection
    if (f.seq <= lastSeq) { idsReplay++; *reason = "replay: old sequence number"; return false; }
    // 4. Decryption
    if (!decryptPayload(f.body, f.seq, payloadOut)) { *reason = "decryption failed"; return false; }
    lastSeq = f.seq;
    *reason = "authentic, fresh, decrypted";
    return true;
  }
  // No security: the gateway trusts every frame
  strncpy(payloadOut, f.body, 63);
  payloadOut[63] = 0;
  *reason = "no checks";
  return true;
}

// Send a frame to the gateway and print the result. Returns true if accepted.
bool deliver(const char* who, const Frame& f) {
  char payload[64] = "";
  const char* reason = "";
  bool ok = gatewayReceive(f, payload, &reason);
  Serial.printf("  %-8s seq=%u -> %s (%s)", who, (unsigned)f.seq, ok ? "ACCEPTED" : "REJECTED", reason);
  if (ok) Serial.printf(" payload=\"%s\"", payload);
  Serial.println();
  if (!ok) Serial.printf("  ALERT: %s from %s\n", reason, who);
  return ok;
}

// ---------- Scenarios ----------
void scenario1() {
  Serial.println("\n[1] Normal traffic");
  for (int i = 0; i < 3; i++) {
    Frame f = makeLegitFrame("temp=24.5");
    captured = f;                      // the attacker can sniff this frame
    deliver("SENSOR", f);
  }
}

void scenario2() {
  Serial.println("\n[2] Unauthorized access: fake command injected without the key");
  Frame f = makeAttackerFrame("temp=99.0 FAN=OFF", legitSeq + 1, ZONE_SENSOR);
  attackWorked[2] = deliver("ATTACKER", f);
}

void scenario3() {
  Serial.println("\n[3] Data breach: attacker sniffs the network");
  Serial.printf("  Attacker sees: id=%s seq=%u body=%s\n", captured.id, (unsigned)captured.seq, captured.body);
  attackWorked[3] = (strstr(captured.body, "temp=") != NULL);
  Serial.printf("  Readable data exposed: %s\n", attackWorked[3] ? "YES" : "NO");
}

void scenario4() {
  Serial.println("\n[4] Tampering: attacker changes a captured frame");
  Frame f = captured;
  if (SECURITY) f.body[0] = (f.body[0] == '0') ? '1' : '0';    // flip one character of the ciphertext
  else strcpy(f.body, "temp=90.0");                             // change the readable value
  attackWorked[4] = deliver("ATTACKER", f);
}

void scenario5() {
  Serial.println("\n[5] Replay: attacker resends an old valid frame");
  attackWorked[5] = deliver("ATTACKER", captured);
}

void scenario6() {
  Serial.println("\n[6] Segmentation: attacker in the guest zone reaches the control network");
  Frame f = makeAttackerFrame("CMD=OPEN_VALVE", legitSeq + 1, ZONE_GUEST);
  attackWorked[6] = deliver("ATTACKER", f);
}

void scenario7() {
  Serial.println("\n[7] DDoS: attacker floods the gateway (5 seconds, 500 frames per second)");
  const int CAPACITY = 100;     // frames the gateway can process per second
  const int RATE_LIMIT = 5;     // frames allowed per second per source (secure mode)
  const int ATTACK_RATE = 500;
  int legitDelivered = 0;
  bool blocked = false;
  for (int t = 0; t < 5; t++) {
    int legitPos = random(ATTACK_RATE + 1);          // when the real frame arrives in this second
    int processed, dropped;
    bool legitOk;
    if (!SECURITY) {
      processed = CAPACITY;                          // gateway is full
      dropped = ATTACK_RATE + 1 - CAPACITY;
      legitOk = (legitPos < CAPACITY);               // real frame lost if it arrives after the gateway is full
    } else {
      int attackerAllowed = blocked ? 0 : RATE_LIMIT;
      dropped = ATTACK_RATE - attackerAllowed;
      processed = attackerAllowed + 1;               // attacker frames allowed + the real frame
      idsRate += dropped;
      if (!blocked) { blocked = true; idsBlocked++; Serial.println("  ALERT: flood detected, attacker source BLOCKED"); }
      legitOk = true;                                // real frame is always handled
    }
    if (legitOk) legitDelivered++;
    Serial.printf("  t=%ds processed=%d dropped=%d gateway load=%d%% real frame: %s\n",
                  t, processed, dropped, processed * 100 / CAPACITY, legitOk ? "DELIVERED" : "LOST");
  }
  Serial.printf("  Real messages delivered: %d of 5\n", legitDelivered);
  attackWorked[7] = (legitDelivered < 5);
}

void summary() {
  Serial.println("\n================ SUMMARY ================");
  Serial.printf("Security: %s\n", SECURITY ? "ON" : "OFF");
  const char* names[8] = {"", "", "Unauthorized access", "Data breach (sniffing)", "Tampering", "Replay", "Segmentation bypass", "DDoS flood"};
  for (int i = 2; i <= 7; i++)
    Serial.printf("%-24s attack %s\n", names[i], attackWorked[i] ? "SUCCEEDED" : "BLOCKED");
  Serial.printf("Detection counters: auth=%d replay=%d acl=%d rate-limit drops=%d blocked sources=%d\n",
                idsAuth, idsReplay, idsAcl, idsRate, idsBlocked);
  Serial.println("=========================================");
}

void setup() {
  Serial.begin(115200);
  delay(500);
  randomSeed(42);                    // same result every run
  Serial.println("=== Week 5 IoT Security Simulation ===");
  Serial.printf("SECURITY = %d (%s)\n", SECURITY, SECURITY ? "protection ON" : "no protection");
  scenario1();
  scenario2();
  scenario3();
  scenario4();
  scenario5();
  scenario6();
  scenario7();
  summary();
}

void loop() {
  delay(1000);                       // simulation finished
}
