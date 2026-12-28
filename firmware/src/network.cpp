#include "network.h"

#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <SecureBox.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "secrets.h"

namespace {
constexpr std::uint16_t kMqttPort = 1883;
constexpr std::uint32_t kReconnectMs = 10000;
constexpr std::uint32_t kConnectTimeoutMs = 2000;
constexpr std::uint32_t kSendSpacingMs = 50;
constexpr char kLabelTelemetry[] = "telemetry";
constexpr char kLabelAck[] = "ack";

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
SendQueue queue;
SecureBox box;
bool keyValid = false;
char deviceId[17];
char topicTelemetry[40];
char topicAck[40];
std::uint32_t bootId = 0;
std::int32_t lastRoundTripMs = -1;

// Writes a number, or null when it is NAN, because JSON has no NAN.
const char *number(char *buffer, std::size_t size, float value, int decimals) {
  if (std::isnan(value)) return "null";
  std::snprintf(buffer, size, "%.*f", decimals, value);
  return buffer;
}

// The server answers "<boot id> <seq>" after it has stored a record.
void onMessage(char *, std::uint8_t *payload, unsigned int length) {
  std::size_t size = 0;
  const char *plain = box.open(kLabelAck, payload, length, size);
  char text[32];
  if (plain == nullptr || size >= sizeof(text)) return;  // not from our server
  std::memcpy(text, plain, size);
  text[size] = '\0';
  char *rest = nullptr;
  if (std::strtoul(text, &rest, 10) != bootId) return;  // meant for an older run
  const std::int32_t roundTrip = queue.acknowledge(std::strtoul(rest, nullptr, 10), millis());
  if (roundTrip >= 0) lastRoundTripMs = roundTrip;
}

void connectMqtt() {
  static std::uint32_t lastAttemptMs = 0;
  static bool attempted = false;
  if (attempted && millis() - lastAttemptMs < kReconnectMs) return;
  attempted = true;
  lastAttemptMs = millis();

  char clientId[32];
  std::snprintf(clientId, sizeof(clientId), "hg-%s-board", deviceId);
  if (mqtt.connect(clientId)) {
    mqtt.subscribe(topicAck);
    queue.rewind();
    Serial.println(F("# MQTT: connected"));
  } else {
    // -2: broker not reachable, -4: broker did not answer in time
    Serial.printf("# MQTT: failed, code %d\n", mqtt.state());
  }
}

void sendNext() {
  static std::uint32_t lastSendMs = 0;
  const std::uint32_t now = millis();
  if (now - lastSendMs < kSendSpacingMs) return;
  Record *record = queue.next(now);
  if (record == nullptr) return;
  lastSendMs = now;

  char hr[12], temperature[12], humidity[12], payload[256];
  std::snprintf(payload, sizeof(payload),
                "{\"boot\":%u,\"seq\":%u,\"age\":%u,\"contact\":%d,\"hr\":%s,\"hr_age\":%u,"
                "\"temp\":%s,\"hum\":%s,\"rssi\":%d,\"rtt\":%d,\"tries\":%u,\"dropped\":%u}",
                bootId, record->seq, now - record->measuredMs, record->contact ? 1 : 0,
                number(hr, sizeof(hr), record->heartRate, 0), record->heartRateAgeS,
                number(temperature, sizeof(temperature), record->temperature, 1),
                number(humidity, sizeof(humidity), record->humidity, 0), record->rssi,
                lastRoundTripMs, record->tries + 1, queue.dropped());

  std::uint8_t nonce[SecureBox::kNonceSize];
  std::uint8_t message[sizeof(payload) + SecureBox::kOverhead];
  ESP.random(nonce, sizeof(nonce));  // hardware random generator
  const std::size_t size =
      box.seal(nonce, kLabelTelemetry, payload, std::strlen(payload), message);
  if (mqtt.publish(topicTelemetry, message, size)) queue.markSent(now);
}
}  // namespace

namespace network {
void begin() {
  bootId = RANDOM_REG32;
  keyValid = box.begin(SECRET_KEY);
  if (!keyValid) Serial.println(F("# ERROR: SECRET_KEY must have 64 hex characters"));
  box.topicId(deviceId);
  std::snprintf(topicTelemetry, sizeof(topicTelemetry), "heatguard/%s/telemetry", deviceId);
  std::snprintf(topicAck, sizeof(topicAck), "heatguard/%s/ack", deviceId);
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);  // stable delay for link measurements
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  wifiClient.setTimeout(kConnectTimeoutMs);
  mqtt.setServer(MQTT_HOST, kMqttPort);
  mqtt.setSocketTimeout(2);
  mqtt.setBufferSize(384);
  mqtt.setCallback(onMessage);
}

void loop() {
  static bool wasConnected = false;
  const bool connected = WiFi.status() == WL_CONNECTED;
  if (connected != wasConnected) {
    wasConnected = connected;
    if (connected) {
      Serial.printf("# Wi-Fi: connected, %s, %d dBm\n", WiFi.localIP().toString().c_str(),
                    WiFi.RSSI());
    } else {
      Serial.println(F("# Wi-Fi: lost"));
    }
  }
  if (!connected || !keyValid) return;  // never send data without encryption
  if (!mqtt.connected()) {
    connectMqtt();
    return;
  }
  mqtt.loop();
  sendNext();
}

void enqueue(Record record) {
  record.rssi = static_cast<std::int8_t>(rssi());
  queue.push(record);
}

int rssi() { return WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0; }
bool online() { return mqtt.connected(); }
std::size_t queued() { return queue.size(); }
}  // namespace network