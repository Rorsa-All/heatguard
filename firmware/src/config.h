#pragma once
#include <Arduino.h>

namespace config {
constexpr std::uint8_t kPinSda = D2;
constexpr std::uint8_t kPinScl = D1;
constexpr std::uint8_t kPinDht = D5;
constexpr std::uint8_t kPinLed = D7;
constexpr std::uint8_t kPinPulse = A0;

constexpr std::uint32_t kSamplePeriodMs = 10;  // 100 Hz PPG
constexpr std::uint32_t kReportPeriodMs = 1000;
constexpr std::uint32_t kDhtPeriodMs = 2000;
constexpr std::uint32_t kBeatFlashMs = 60;
constexpr std::uint32_t kContactIr = 50000;    // tune with the raw view
constexpr std::uint32_t kSensorRetryMs = 3000;
constexpr std::uint32_t kHeartRateHoldMs = 10000;  // reuse the last good value
constexpr bool kUseAnalogBackup = false;  // true only with a Pulse Sensor on A0
constexpr float kHighPulseBpm = 60.0f;           // warning threshold
constexpr std::uint32_t kHighPulseMs = 10000;     // must stay high this long
}  // namespace config