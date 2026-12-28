#include "SecureBox.h"

#include <bearssl/bearssl.h>

#include <cstdio>
#include <cstring>

bool SecureBox::begin(const char *keyHex) {
  if (std::strlen(keyHex) != 2 * kKeySize) return false;
  const auto digit = [](char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  for (std::size_t i = 0; i < kKeySize; ++i) {
    const int high = digit(keyHex[2 * i]);
    const int low = digit(keyHex[2 * i + 1]);
    if (high < 0 || low < 0) return false;
    key_[i] = static_cast<std::uint8_t>(high * 16 + low);
  }
  return true;
}

std::size_t SecureBox::seal(const std::uint8_t *nonce, const char *label, const char *text,
                            std::size_t length, std::uint8_t *out) const {
  std::memcpy(out, nonce, kNonceSize);
  std::uint8_t *body = out + kNonceSize;
  std::memcpy(body, text, length);
  br_poly1305_ctmul32_run(key_, nonce, body, length, label, std::strlen(label),
                          body + length, br_chacha20_ct_run, 1);
  return length + kOverhead;
}

const char *SecureBox::open(const char *label, std::uint8_t *message, std::size_t length,
                            std::size_t &textLength) const {
  if (length < kOverhead) return nullptr;
  std::uint8_t *body = message + kNonceSize;
  textLength = length - kOverhead;
  std::uint8_t tag[kTagSize];
  br_poly1305_ctmul32_run(key_, message, body, textLength, label, std::strlen(label), tag,
                          br_chacha20_ct_run, 0);
  std::uint8_t difference = 0;  // compare without leaking where bytes differ
  for (std::size_t i = 0; i < kTagSize; ++i) difference |= tag[i] ^ body[textLength + i];
  return difference == 0 ? reinterpret_cast<const char *>(body) : nullptr;
}

void SecureBox::topicId(char *out) const {
  std::uint8_t hash[br_sha256_SIZE];
  br_sha256_context context;
  br_sha256_init(&context);
  br_sha256_update(&context, "heatguard-topic", 15);
  br_sha256_update(&context, key_, sizeof(key_));
  br_sha256_out(&context, hash);
  for (int i = 0; i < 8; ++i) std::snprintf(out + 2 * i, 3, "%02x", hash[i]);
}