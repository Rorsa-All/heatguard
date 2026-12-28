#pragma once
#include <cstddef>
#include <cstdint>

// End-to-end encryption with ChaCha20-Poly1305 (RFC 8439). A broker or anyone
// listening sees random bytes, and a changed or forged message is rejected.
// Message layout: nonce (12 bytes), ciphertext, tag (16 bytes).
class SecureBox {
 public:
  static constexpr std::size_t kKeySize = 32;
  static constexpr std::size_t kNonceSize = 12;
  static constexpr std::size_t kTagSize = 16;
  static constexpr std::size_t kOverhead = kNonceSize + kTagSize;

  // keyHex: 64 hexadecimal characters. Returns false when it is not valid.
  bool begin(const char *keyHex);

  // Encrypts text into out, which needs length + kOverhead bytes. The nonce
  // must be random and never repeat. The label ties a message to its topic.
  std::size_t seal(const std::uint8_t *nonce, const char *label, const char *text,
                   std::size_t length, std::uint8_t *out) const;

  // Decrypts in place. Returns the text inside message, or nullptr when the
  // message is damaged or was not made with our key.
  const char *open(const char *label, std::uint8_t *message, std::size_t length,
                   std::size_t &textLength) const;

  // Hard to guess topic name derived from the key: 16 hex characters + '\0'.
  void topicId(char *out) const;

 private:
  std::uint8_t key_[kKeySize]{};
};