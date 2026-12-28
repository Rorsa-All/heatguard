#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

// One measurement waiting to be delivered.
struct Record {
  std::uint32_t seq = 0;
  std::uint32_t measuredMs = 0;
  std::uint32_t sentMs = 0;
  std::uint8_t tries = 0;
  bool contact = false;
  float heartRate = 0.0f;
  std::uint16_t heartRateAgeS = 0;
  float temperature = 0.0f;
  float humidity = 0.0f;
  std::int8_t rssi = 0;  // 0 = no Wi-Fi at that moment
};

// Keeps measurements until the server confirms them, so a Wi-Fi loss does not
// lose data. When the queue is full, the oldest record is dropped.
class SendQueue {
 public:
  static constexpr std::size_t kCapacity = 300;  // 5 minutes at 1 record/s
  static constexpr std::uint32_t kAckTimeoutMs = 3000;

  void push(Record record) {
    if (size_ == kCapacity) {
      head_ = (head_ + 1) % kCapacity;
      --size_;
      if (unsent_ > 0) --unsent_;
      ++dropped_;
    }
    record.seq = nextSeq_++;
    at(size_++) = record;
  }

  // Next record to transmit, or nullptr when all are sent and in flight.
  Record *next(std::uint32_t nowMs) {
    // No confirmation for too long: send again from the oldest record.
    if (unsent_ > 0 && nowMs - at(0).sentMs > kAckTimeoutMs) unsent_ = 0;
    return unsent_ < size_ ? &at(unsent_) : nullptr;
  }

  void markSent(std::uint32_t nowMs) {
    Record &record = at(unsent_++);
    record.sentMs = nowMs;
    if (record.tries < 255) ++record.tries;
  }

  // Removes every record up to seq. Returns the round trip time in ms, or -1
  // when the record was sent more than once and the time is ambiguous.
  std::int32_t acknowledge(std::uint32_t seq, std::uint32_t nowMs) {
    std::int32_t roundTrip = -1;
    while (size_ > 0 && at(0).seq <= seq) {
      if (at(0).seq == seq && at(0).tries == 1) {
        roundTrip = static_cast<std::int32_t>(nowMs - at(0).sentMs);
      }
      head_ = (head_ + 1) % kCapacity;
      --size_;
      if (unsent_ > 0) --unsent_;
    }
    return roundTrip;
  }

  void rewind() { unsent_ = 0; }  // after a lost connection
  std::size_t size() const { return size_; }
  std::uint32_t dropped() const { return dropped_; }

 private:
  Record &at(std::size_t i) { return records_[(head_ + i) % kCapacity]; }

  std::array<Record, kCapacity> records_{};
  std::size_t head_ = 0;
  std::size_t size_ = 0;
  std::size_t unsent_ = 0;
  std::uint32_t nextSeq_ = 1;
  std::uint32_t dropped_ = 0;
};