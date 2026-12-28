// HeatGuard: reads the sensors, prints one CSV row per second and sends it by MQTT.
// Serial monitor commands:
//   r  switch the raw pulse signal on or off
//   s  scan the I2C bus and print the state of both lines
#include <Arduino.h>
#include <DHT.h>
#include <MAX30105.h>
#include <Mlx90614Protocol.h>
#include <PulseDetector.h>
#include <Wire.h>
#include <algorithm>
#include <array>
#include <cmath>

#include "config.h"
#include "network.h"

namespace {
DHT dht(config::kPinDht, DHT11);
MAX30105 maxSensor;
PulseDetector detector;

bool useMax30102 = false;
bool skinContact = false;
bool rawView = false;
bool warning = false;
std::uint32_t sampleTimeMs = 0;
std::uint32_t lastBeatMs = 0;
float humidity = NAN;
float dhtTemperature = NAN;

// Shows which sensors answer, so wiring faults can be told from code faults.
void scanI2c() {
  // With nobody talking, pull-ups must keep both lines HIGH.
  Serial.printf("# I2C idle: SDA(D2)=%s SCL(D1)=%s\n",
                digitalRead(config::kPinSda) ? "HIGH" : "LOW",
                digitalRead(config::kPinScl) ? "HIGH" : "LOW");
  int found = 0;
  for (std::uint8_t address = 0x08; address < 0x78; ++address) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() != 0) continue;
    ++found;
    const char *name = address == mlx90614::kAddress ? "GY-906"
                       : address == MAX30105_ADDRESS ? "MAX30102"
                                                     : "unknown";
    Serial.printf("# I2C device 0x%02X: %s\n", address, name);
  }
  Serial.printf("# I2C devices found: %d\n", found);
}

void handleSample(float sample) {
  if (detector.update(sampleTimeMs, sample)) lastBeatMs = millis();
  if (rawView) Serial.println(sample, 0);
}

void sampleMax30102() {
  maxSensor.check();
  while (maxSensor.available()) {
    const std::uint32_t ir = maxSensor.getFIFOIR();
    maxSensor.nextSample();
    sampleTimeMs += config::kSamplePeriodMs;  // the sensor keeps exact timing
    const bool contact = ir > config::kContactIr;
    if (contact != skinContact) {
      skinContact = contact;
      detector.reset();
    }
    // More blood means less reflected light, so invert the signal.
    if (contact) handleSample(-static_cast<float>(ir));
    else if (rawView) Serial.println(ir);
  }
}

void samplePulseSensor() {
  static std::uint32_t lastSampleMs = 0;
  const std::uint32_t now = millis();
  if (now - lastSampleMs < config::kSamplePeriodMs) return;
  lastSampleMs = now;
  sampleTimeMs = now;
  handleSample(static_cast<float>(analogRead(config::kPinPulse)));
}

// Tries again later, so a loose wire does not need a RESET after it is fixed.
void findMax30102() {
  // 100 kHz is the limit of the MLX90614 on the shared bus.
  useMax30102 = maxSensor.begin(Wire, I2C_SPEED_STANDARD);
  if (!useMax30102) return;
  // LED 9.4 mA, average 4, red + IR, 400 samples/s, 411 us, range 4096:
  // 400 / 4 gives 100 samples per second.
  maxSensor.setup(0x2F, 4, 2, 400, 411, 4096);
  detector.reset();
  skinContact = false;
  Serial.println(F("# MAX30102: found"));
}

// Warns when the pulse stays above the threshold for long enough. It uses the
// median of the last 5 readings, so one or two wrong values change nothing.
void updateWarning(float bpm) {
  static std::array<float, 5> readings{};
  static std::size_t count = 0;
  static std::size_t next = 0;
  static bool wasHigh = false;
  static std::uint32_t highSinceMs = 0;

  if (std::isnan(bpm)) {
    count = 0;  // no finger or no pulse: start again
    next = 0;
  } else {
    readings[next] = bpm;
    next = (next + 1) % readings.size();
    count = std::min(count + 1, readings.size());
  }

  bool isHigh = false;
  if (count >= 3) {
    auto sorted = readings;
    std::sort(sorted.begin(), sorted.begin() + count);
    isHigh = sorted[count / 2] > config::kHighPulseBpm;
  }
  if (isHigh && !wasHigh) highSinceMs = millis();
  wasHigh = isHigh;

  const bool active = isHigh && millis() - highSinceMs >= config::kHighPulseMs;
  if (active != warning) Serial.println(active ? F("# WARNING: high pulse") : F("# Warning over"));
  warning = active;
}

void report() {
  static float heldBpm = NAN;
  static std::uint32_t heldMs = 0;
  const std::uint32_t now = millis();

  const float bpm = detector.bpm(sampleTimeMs);
  if (!useMax30102) skinContact = !std::isnan(bpm);
  if (!std::isnan(bpm)) {
    heldBpm = bpm;
    heldMs = now;
  }
  // Bridge short gaps with the last good value, but never hide its age.
  if (!skinContact || now - heldMs > config::kHeartRateHoldMs) heldBpm = NAN;
  updateWarning(heldBpm);

  Record record;
  record.measuredMs = now;
  record.contact = skinContact;
  record.heartRate = heldBpm;
  record.heartRateAgeS = std::isnan(heldBpm) ? 0 : (now - heldMs) / 1000;
  record.temperature = dhtTemperature;
  record.humidity = humidity;
  network::enqueue(record);

  if (rawView) return;
  Serial.printf("%lu,%s,%d,%.0f,%u,%.1f,%.0f,%d,%s,%u\n", millis(),
                useMax30102 ? "max30102" : "none", skinContact ? 1 : 0, heldBpm,
                record.heartRateAgeS, dhtTemperature, humidity, network::rssi(),
                network::online() ? "online" : "offline", network::queued());
}
}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(config::kPinLed, OUTPUT);
  dht.begin();
  Wire.begin(config::kPinSda, config::kPinScl);
  delay(500);

  Serial.println();
  scanI2c();

  findMax30102();
  if (!useMax30102) Serial.println(F("# MAX30102: NOT found, trying again"));
  network::begin();
  Serial.println(F("ms,source,contact,hr_bpm,hr_age_s,temp_c,humidity_pct,rssi_dbm,link,queued"));
}

void loop() {
  static std::uint32_t lastReportMs = 0;
  static std::uint32_t lastDhtMs = 0;
  static std::uint32_t lastSensorTryMs = 0;

  if (useMax30102) sampleMax30102();
  else if (config::kUseAnalogBackup) samplePulseSensor();

  network::loop();

  const std::uint32_t now = millis();
  // Steady light: warning. Short flashes: heartbeats.
  digitalWrite(config::kPinLed,
               warning || (lastBeatMs != 0 && now - lastBeatMs < config::kBeatFlashMs));

  if (Serial.available()) {
    const int command = Serial.read();
    if (command == 'r') rawView = !rawView;
    if (command == 's') scanI2c();
  }

  if (!useMax30102 && now - lastSensorTryMs >= config::kSensorRetryMs) {
    lastSensorTryMs = now;
    findMax30102();
  }
  if (now - lastDhtMs >= config::kDhtPeriodMs) {
    lastDhtMs = now;
    humidity = dht.readHumidity();
    dhtTemperature = dht.readTemperature();
  }
  if (now - lastReportMs >= config::kReportPeriodMs) {
    lastReportMs = now;
    report();
  }
  yield();
}