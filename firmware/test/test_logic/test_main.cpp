#include <unity.h>

#include <cmath>
#include <random>

#include <Mlx90614Protocol.h>
#include <PulseDetector.h>

void setUp() {}
void tearDown() {}

namespace {
// Synthetic PPG: main peak, dicrotic wave, breathing drift and noise.
float measure(float bpm, float amplitude, float noise, int seconds = 20) {
  PulseDetector detector;
  std::mt19937 generator(1);
  std::normal_distribution<float> random(0.0f, noise);
  const float period = 60.0f / bpm;
  std::uint32_t timeMs = 0;
  for (; timeMs < static_cast<std::uint32_t>(seconds) * 1000; timeMs += 10) {
    const float t = timeMs / 1000.0f;
    const float phase = std::fmod(t, period) / period;
    const float peak = std::exp(-std::pow((phase - 0.2f) / 0.08f, 2.0f));
    const float dicrotic = 0.35f * std::exp(-std::pow((phase - 0.5f) / 0.09f, 2.0f));
    const float drift = 0.5f * std::sin(2.0f * 3.14159f * 0.2f * t);
    detector.update(timeMs, 100000.0f + amplitude * (peak + dicrotic + drift) + random(generator));
  }
  return detector.bpm(timeMs);
}

void testHeartRates() {
  for (const float bpm : {50.0f, 72.0f, 100.0f, 140.0f, 170.0f}) {
    TEST_ASSERT_FLOAT_WITHIN(3.0f, bpm, measure(bpm, 500.0f, 25.0f));
  }
}

void testFlatSignalHasNoHeartRate() {
  TEST_ASSERT_TRUE(std::isnan(measure(72.0f, 0.0f, 0.0f)));
}

void testHeartRateExpiresWhenSignalStops() {
  PulseDetector detector;
  for (std::uint32_t t = 0; t < 10000; t += 10) {
    detector.update(t, std::sin(2.0f * 3.14159f * 1.2f * t / 1000.0f));
  }
  TEST_ASSERT_FALSE(std::isnan(detector.bpm(10000)));
  TEST_ASSERT_TRUE(std::isnan(detector.bpm(14000)));
}

void testMlxDecoding() {
  // Example frame from the MLX90614 datasheet: 0x3AD2 with checksum 0x30.
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 28.01f, mlx90614::decode(0x07, 0xD2, 0x3A, 0x30));
  TEST_ASSERT_TRUE(std::isnan(mlx90614::decode(0x07, 0xD2, 0x3A, 0x31)));
}
}  // namespace

int main() {
  UNITY_BEGIN();
  RUN_TEST(testHeartRates);
  RUN_TEST(testFlatSignalHasNoHeartRate);
  RUN_TEST(testHeartRateExpiresWhenSignalStops);
  RUN_TEST(testMlxDecoding);
  return UNITY_END();
}
