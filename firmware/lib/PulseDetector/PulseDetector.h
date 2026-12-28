#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

// Finds heartbeats and heart rate in a PPG signal sampled at 100 Hz.
// A heartbeat must appear as a RISING edge, so invert the MAX30102 signal.
//
// Heart rate comes from autocorrelation: the last 8 s of signal are compared
// with a shifted copy, and the shift that matches best is one heartbeat long.
// This works on weak signals where single beats are hard to separate.
class PulseDetector {
 public:
  void reset();

  // Feeds one sample. Returns true when it looks like a new beat (for the LED).
  bool update(std::uint32_t timeMs, float sample);

  // Heart rate, or NAN when there is no clear rhythm.
  float bpm(std::uint32_t nowMs) const;

 private:
  static constexpr std::size_t kBlock = 4;     // 100 Hz -> 25 Hz
  static constexpr std::size_t kWindow = 200;  // 8 s at 25 Hz
  static constexpr std::size_t kMinWindow = 125;

  bool detectBeat(std::uint32_t timeMs, float sample);

  std::array<float, kWindow> window_{};
  std::size_t count_ = 0;
  std::size_t next_ = 0;
  float blockSum_ = 0.0f;
  std::size_t blockCount_ = 0;
  float origin_ = 0.0f;
  bool hasSample_ = false;
  std::uint32_t lastSampleMs_ = 0;

  std::uint32_t lastBeatMs_ = 0;
  bool armed_ = false;
  float baseline_ = 0.0f;
  float filtered_ = 0.0f;
  float envelope_ = 0.0f;
};