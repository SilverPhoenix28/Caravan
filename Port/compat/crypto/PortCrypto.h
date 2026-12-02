// Ciphers and hashes behind the Linux CryptoAPI / BCrypt shims.
//
// The client decrypts GRF data with two Windows APIs:
//   - Archive/PakCrypto.cpp: CryptoAPI, MD5 of a secret -> RC4 key (128-bit, the
//     default length of the default PROV_RSA_FULL provider) -> RC4 decrypt.
//   - Utility/AES.cpp: BCrypt AES in ECB, CBC or CFB mode, optionally with
//     PKCS#7 block padding.
// This module reproduces exactly those results without the OS, so that the
// same code runs on Linux. Port/tests/CryptoTest.cpp checks it against the
// real Windows APIs.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace port::crypto {

// --- MD5 (RFC 1321) ----------------------------------------------------------
class Md5 {
 public:
  Md5();
  void Update(const std::uint8_t* data, std::size_t size);
  // Finishes the hash; the object must not be updated afterwards.
  std::array<std::uint8_t, 16> Final();

 private:
  void Block(const std::uint8_t* block);

  std::uint32_t state_[4];
  std::uint64_t length_ = 0;
  std::uint8_t buffer_[64];
  std::size_t buffered_ = 0;
};

// --- RC4 ------------------------------------------------------------------------
class Rc4 {
 public:
  explicit Rc4(std::span<const std::uint8_t> key);
  // Encrypts or decrypts in place (the same operation).
  void Apply(std::uint8_t* data, std::size_t size);

 private:
  std::uint8_t s_[256];
  std::uint8_t i_ = 0;
  std::uint8_t j_ = 0;
};

// --- AES (FIPS 197), 128/192/256-bit keys -----------------------------------------
class Aes {
 public:
  // Returns false for a key that is not 16, 24 or 32 bytes long.
  bool SetKey(std::span<const std::uint8_t> key);
  void EncryptBlock(const std::uint8_t in[16], std::uint8_t out[16]) const;
  void DecryptBlock(const std::uint8_t in[16], std::uint8_t out[16]) const;

 private:
  // Expanded key, (rounds_ + 1) round keys of 16 bytes.
  std::uint8_t roundKeys_[240] = {};
  int rounds_ = 0;
};

// Chaining modes of BCRYPT_CHAINING_MODE. CFB is BCrypt's default CFB, which
// processes one byte at a time (BCRYPT_MESSAGE_BLOCK_LENGTH = 1, i.e. CFB-8).
enum class AesMode { Ecb, Cbc, Cfb8 };

// NTSTATUS values BCryptDecrypt returns.
constexpr std::int32_t kStatusSuccess = 0;
constexpr std::int32_t kStatusInvalidBufferSize = static_cast<std::int32_t>(0xC0000206);
constexpr std::int32_t kStatusBufferTooSmall = static_cast<std::int32_t>(0xC0000023);
constexpr std::int32_t kStatusDataError = static_cast<std::int32_t>(0xC000003E);
constexpr std::int32_t kStatusInvalidParameter = static_cast<std::int32_t>(0xC000000D);

// Same contract as BCryptDecrypt on an AES key:
//   - `iv` (16 bytes, or empty for ECB) is updated in place to the chaining
//     value after the call, as BCrypt does;
//   - `padding` strips PKCS#7 padding (BCRYPT_BLOCK_PADDING);
//   - `output` null asks only for the size, written to `*result`;
//   - an `output` smaller than the result fails with kStatusBufferTooSmall.
std::int32_t AesDecrypt(const Aes& aes, AesMode mode, const std::uint8_t* input, std::size_t inputSize, std::span<std::uint8_t> iv,
                        bool padding, std::uint8_t* output, std::size_t outputSize, std::uint32_t* result);

}  // namespace port::crypto
