#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>

// Pure MLX90614 maths without I2C calls, so it can be tested on a PC.
namespace mlx90614 {
constexpr std::uint8_t kAddress = 0x5A;
constexpr std::uint8_t kRegAmbient = 0x06;
constexpr std::uint8_t kRegObject = 0x07;

inline std::uint8_t crc8(const std::uint8_t *data, std::size_t length) {
  std::uint8_t crc = 0;
  for (std::size_t i = 0; i < length; ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit) {
      crc = static_cast<std::uint8_t>((crc & 0x80) ? (crc << 1) ^ 0x07 : crc << 1);
    }
  }
  return crc;
}

// Returns degrees Celsius, or NAN when the checksum or error flag is bad.
inline float decode(std::uint8_t reg, std::uint8_t low, std::uint8_t high,
                    std::uint8_t checksum) {
  const std::uint8_t frame[] = {kAddress << 1, reg, (kAddress << 1) | 1, low, high};
  if (crc8(frame, sizeof(frame)) != checksum || (high & 0x80)) return NAN;
  return static_cast<float>((high << 8) | low) * 0.02f - 273.15f;
}
}  // namespace mlx90614
