#include "PulseDetector.h"

#include <algorithm>
#include <cmath>

namespace {
// Beat detection (LED only)
constexpr float kBaselineGain = 1.0f / 16.0f;  // removes drift below 1 Hz
constexpr float kSmoothingGain = 0.25f;        // removes fast noise
constexpr float kEnvelopeDecay = 0.995f;
constexpr float kThresholdRatio = 0.6f;
constexpr std::uint32_t kMinBeatMs = 300;
constexpr std::uint32_t kLostBeatMs = 1500;

// Heart rate
constexpr float kRateHz = 25.0f;
constexpr int kHalfTrend = 12;           // 1 s moving average is the trend
constexpr int kMinLag = 8;               // about 185 bpm
constexpr int kMaxLag = 38;              // about 40 bpm
constexpr float kMinCorrelation = 0.5f;  // below this there is no clear rhythm
constexpr float kFirstPeakRatio = 0.75f;
constexpr float kClipRatio = 2.0f;       // limits short spikes
constexpr float kMovementRatio = 6.0f;
constexpr int kMinCleanLength = 88;      // 3.5 s
constexpr std::uint32_t kStaleMs = 2000;
}  // namespace

void PulseDetector::reset() { *this = PulseDetector{}; }

bool PulseDetector::update(std::uint32_t timeMs, float sample) {
  if (!hasSample_) {
    origin_ = sample;
    lastBeatMs_ = timeMs;
    hasSample_ = true;
  }
  sample -= origin_;  // small numbers keep float precision
  lastSampleMs_ = timeMs;

  // Averaging 4 samples also cancels 50 Hz flicker from room lights.
  blockSum_ += sample;
  if (++blockCount_ == kBlock) {
    window_[next_] = blockSum_ / kBlock;
    next_ = (next_ + 1) % kWindow;
    count_ = std::min(count_ + 1, kWindow);
    blockSum_ = 0.0f;
    blockCount_ = 0;
  }
  return detectBeat(timeMs, sample);
}

bool PulseDetector::detectBeat(std::uint32_t timeMs, float sample) {
  baseline_ += (sample - baseline_) * kBaselineGain;
  filtered_ += ((sample - baseline_) - filtered_) * kSmoothingGain;
  envelope_ = std::max(filtered_, envelope_ * kEnvelopeDecay);

  const std::uint32_t sinceBeat = timeMs - lastBeatMs_;
  if (sinceBeat > kLostBeatMs) {
    // A movement peak would hide real beats, so forget it.
    envelope_ = std::max(filtered_, 0.0f);
    lastBeatMs_ = timeMs;
  }
  if (filtered_ < 0.0f) armed_ = true;
  if (!armed_ || filtered_ <= envelope_ * kThresholdRatio || sinceBeat < kMinBeatMs) {
    return false;
  }
  armed_ = false;
  lastBeatMs_ = timeMs;
  return true;
}

float PulseDetector::bpm(std::uint32_t nowMs) const {
  if (count_ < kMinWindow || nowMs - lastSampleMs_ > kStaleMs) return NAN;
  const int total = static_cast<int>(count_);
  const std::size_t start = (next_ + kWindow - count_) % kWindow;
  // Read the window oldest first and smooth it a little (weights 1-2-1).
  const auto raw = [&](int i) {
    return window_[(start + std::clamp(i, 0, total - 1)) % kWindow];
  };
  const auto at = [&](int i) { return 0.25f * (raw(i - 1) + 2.0f * raw(i) + raw(i + 1)); };

  // Remove the slow trend with a centred moving average.
  std::array<float, kWindow> signal;
  const int length = total - 2 * kHalfTrend;
  float sum = 0.0f;
  for (int i = 0; i < 2 * kHalfTrend + 1; ++i) sum += at(i);
  for (int i = 0; i < length; ++i) {
    signal[i] = at(i + kHalfTrend) - sum / (2 * kHalfTrend + 1);
    if (i + 1 < length) sum += at(i + 2 * kHalfTrend + 1) - at(i);
  }

  // A finger movement is far larger than a pulse. Use only the part after it.
  std::array<float, kWindow> sorted;
  for (int i = 0; i < length; ++i) sorted[i] = std::fabs(signal[i]);
  std::nth_element(sorted.begin(), sorted.begin() + length / 2, sorted.begin() + length);
  const float typical = sorted[length / 2];
  if (typical <= 0.0f) return NAN;
  int first = 0;
  for (int i = 0; i < length; ++i) {
    if (std::fabs(signal[i]) > typical * kMovementRatio) first = i + kHalfTrend;
  }
  if (length - first < kMinCleanLength) return NAN;
  const float limit = typical * kClipRatio;
  for (int i = first; i < length; ++i) signal[i] = std::clamp(signal[i], -limit, limit);

  std::array<float, kMaxLag + 2> correlation{};
  float best = 0.0f;
  for (int lag = kMinLag - 1; lag <= kMaxLag + 1; ++lag) {
    float cross = 0.0f, energyA = 0.0f, energyB = 0.0f;
    for (int i = first; i + lag < length; ++i) {
      cross += signal[i] * signal[i + lag];
      energyA += signal[i] * signal[i];
      energyB += signal[i + lag] * signal[i + lag];
    }
    const float energy = std::sqrt(energyA * energyB);
    correlation[lag] = energy > 0.0f ? cross / energy : 0.0f;
  }
  const auto isPeak = [&](int lag) {
    return correlation[lag] >= correlation[lag - 1] && correlation[lag] > correlation[lag + 1];
  };
  for (int lag = kMinLag; lag <= kMaxLag; ++lag) {
    if (isPeak(lag)) best = std::max(best, correlation[lag]);
  }
  if (best < kMinCorrelation) return NAN;

  // Two beats also match well, so take the first strong peak.
  for (int lag = kMinLag; lag <= kMaxLag; ++lag) {
    if (!isPeak(lag) || correlation[lag] < best * kFirstPeakRatio) continue;
    const float left = correlation[lag - 1], mid = correlation[lag], right = correlation[lag + 1];
    const float curve = left - 2.0f * mid + right;
    const float shift = curve != 0.0f ? 0.5f * (left - right) / curve : 0.0f;
    return 60.0f * kRateHz / (lag + shift);
  }
  return NAN;
}