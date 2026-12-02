// compat/crypto must decrypt exactly like the Windows APIs the client calls
// (Archive/PakCrypto.cpp: CryptoAPI MD5 -> RC4; Utility/AES.cpp: BCrypt AES).
//
// Everywhere: published test vectors (RFC 1321, FIPS 197, NIST SP 800-38A).
// On Windows: also random inputs run through both the real APIs, with the
// same calls and flags as the client, and through compat/crypto.
#include <cstdint>
#include <cstring>
#include <random>
#include <vector>

#include "TestMain.h"
#include "compat/crypto/PortCrypto.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <wincrypt.h>
#endif

namespace crypto = port::crypto;

namespace {

std::vector<std::uint8_t> Hex(const char* text) {
  std::vector<std::uint8_t> bytes;
  for (std::size_t index = 0; text[index] != 0 && text[index + 1] != 0; index += 2) {
    auto nibble = [](char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
    bytes.push_back(static_cast<std::uint8_t>(nibble(text[index]) * 16 + nibble(text[index + 1])));
  }
  return bytes;
}

bool Md5Is(const char* text, const char* expected) {
  crypto::Md5 md5;
  md5.Update(reinterpret_cast<const std::uint8_t*>(text), std::strlen(text));
  const auto digest = md5.Final();
  return std::vector<std::uint8_t>(digest.begin(), digest.end()) == Hex(expected);
}

// The client's PakCrypto path, in compat/crypto.
std::vector<std::uint8_t> PortRc4(const std::vector<std::uint8_t>& secret, std::vector<std::uint8_t> data) {
  crypto::Md5 md5;
  md5.Update(secret.data(), secret.size());
  const auto key = md5.Final();
  crypto::Rc4 rc4(key);
  rc4.Apply(data.data(), data.size());
  return data;
}

struct AesResult {
  std::int32_t status = 0;
  std::uint32_t size = 0;
  std::vector<std::uint8_t> output;
  std::vector<std::uint8_t> iv;
};

AesResult PortAes(const std::vector<std::uint8_t>& key, crypto::AesMode mode, std::vector<std::uint8_t> iv,
                  const std::vector<std::uint8_t>& input, bool padding, std::size_t outputSize) {
  crypto::Aes aes;
  aes.SetKey(key);
  AesResult result;
  result.output.assign(outputSize == 0 ? 16 : outputSize, 0);
  result.status = crypto::AesDecrypt(aes, mode, input.data(), input.size(), iv, padding, result.output.data(), outputSize,
                                     &result.size);
  result.output.resize(outputSize);
  result.iv = iv;
  return result;
}

#if defined(_WIN32)
std::vector<std::uint8_t> WindowsRc4(const std::vector<std::uint8_t>& secret, std::vector<std::uint8_t> data) {
  HCRYPTPROV provider = 0;
  HCRYPTHASH hash = 0;
  HCRYPTKEY key = 0;
  DWORD length = static_cast<DWORD>(data.size());
  if (!CryptAcquireContextA(&provider, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT) ||
      !CryptCreateHash(provider, CALG_MD5, 0, 0, &hash) ||
      !CryptHashData(hash, secret.data(), static_cast<DWORD>(secret.size()), 0) ||
      !CryptDeriveKey(provider, CALG_RC4, hash, CRYPT_EXPORTABLE, &key) ||
      !CryptDecrypt(key, 0, TRUE, 0, data.data(), &length)) {
    data.clear();
  }
  if (key != 0) CryptDestroyKey(key);
  if (hash != 0) CryptDestroyHash(hash);
  if (provider != 0) CryptReleaseContext(provider, 0);
  return data;
}

AesResult WindowsAes(const std::vector<std::uint8_t>& key, crypto::AesMode mode, std::vector<std::uint8_t> iv,
                     std::vector<std::uint8_t> input, bool padding, std::size_t outputSize) {
  AesResult result;
  BCRYPT_ALG_HANDLE algorithm = nullptr;
  BCRYPT_KEY_HANDLE handle = nullptr;
  BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_AES_ALGORITHM, nullptr, 0);
  ULONG objectLength = 0;
  ULONG written = 0;
  BCryptGetProperty(algorithm, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&objectLength), sizeof(objectLength), &written, 0);
  std::vector<UCHAR> object(objectLength);
  std::vector<UCHAR> secret(key.begin(), key.end());
  BCryptGenerateSymmetricKey(algorithm, &handle, object.data(), objectLength, secret.data(), static_cast<ULONG>(secret.size()), 0);
  const wchar_t* name = mode == crypto::AesMode::Ecb   ? BCRYPT_CHAIN_MODE_ECB
                        : mode == crypto::AesMode::Cbc ? BCRYPT_CHAIN_MODE_CBC
                                                       : BCRYPT_CHAIN_MODE_CFB;
  BCryptSetProperty(handle, BCRYPT_CHAINING_MODE, reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(name)),
                    static_cast<ULONG>((std::wcslen(name) + 1) * sizeof(wchar_t)), 0);
  // Same output convention as Utility/AES.cpp: a 16-byte scratch buffer when
  // the caller's output is empty.
  UCHAR scratch[16] = {};
  result.output.assign(outputSize, 0);
  ULONG size = 0;
  result.status = BCryptDecrypt(handle, input.data(), static_cast<ULONG>(input.size()), nullptr,
                                mode == crypto::AesMode::Ecb ? nullptr : iv.data(),
                                mode == crypto::AesMode::Ecb ? 0 : static_cast<ULONG>(iv.size()),
                                outputSize == 0 ? scratch : result.output.data(), static_cast<ULONG>(outputSize), &size,
                                padding ? BCRYPT_BLOCK_PADDING : 0);
  result.size = size;
  result.iv = iv;
  BCryptDestroyKey(handle);
  BCryptCloseAlgorithmProvider(algorithm, 0);
  return result;
}
#endif

}  // namespace

int main() {
  // RFC 1321 appendix A.5.
  PORT_CHECK(Md5Is("", "d41d8cd98f00b204e9800998ecf8427e"));
  PORT_CHECK(Md5Is("abc", "900150983cd24fb0d6963f7d28e17f72"));
  PORT_CHECK(Md5Is("12345678901234567890123456789012345678901234567890123456789012345678901234567890",
                   "57edf4a22be3c955ac49da2e2107b67a"));

  // RC4 (key "Key", plaintext "Plaintext").
  {
    const std::vector<std::uint8_t> key = {'K', 'e', 'y'};
    std::vector<std::uint8_t> data = {'P', 'l', 'a', 'i', 'n', 't', 'e', 'x', 't'};
    crypto::Rc4 rc4(key);
    rc4.Apply(data.data(), data.size());
    PORT_CHECK(data == Hex("bbf316e8d940af0ad3"));
  }

  // FIPS 197 appendix C.1 / C.3.
  {
    crypto::Aes aes;
    PORT_CHECK(aes.SetKey(Hex("000102030405060708090a0b0c0d0e0f")));
    const auto plain = Hex("00112233445566778899aabbccddeeff");
    std::uint8_t cipher[16];
    aes.EncryptBlock(plain.data(), cipher);
    PORT_CHECK(std::vector<std::uint8_t>(cipher, cipher + 16) == Hex("69c4e0d86a7b0430d8cdb78070b4c55a"));
    std::uint8_t back[16];
    aes.DecryptBlock(cipher, back);
    PORT_CHECK(std::vector<std::uint8_t>(back, back + 16) == plain);
    PORT_CHECK(aes.SetKey(Hex("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f")));
    aes.EncryptBlock(plain.data(), cipher);
    PORT_CHECK(std::vector<std::uint8_t>(cipher, cipher + 16) == Hex("8ea2b7ca516745bfeafc49904b496089"));
  }

  // NIST SP 800-38A F.2.2 (CBC-AES128 decrypt, first two blocks) and F.3.8 (CFB8-AES128 decrypt).
  {
    const auto key = Hex("2b7e151628aed2a6abf7158809cf4f3c");
    const auto iv = Hex("000102030405060708090a0b0c0d0e0f");
    const auto cbc = PortAes(key, crypto::AesMode::Cbc, iv,
                             Hex("7649abac8119b246cee98e9b12e9197d5086cb9b507219ee95db113a917678b2"), false, 32);
    PORT_CHECK(cbc.status == 0 && cbc.size == 32);
    PORT_CHECK(cbc.output == Hex("6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e51"));
    PORT_CHECK(cbc.iv == Hex("5086cb9b507219ee95db113a917678b2"));
    const auto cfb = PortAes(key, crypto::AesMode::Cfb8, iv, Hex("3b79424c9c0dd436bace9e0ed4586a4f32b9"), false, 18);
    PORT_CHECK(cfb.status == 0 && cfb.output == Hex("6bc1bee22e409f96e93d7e117393172aae2d"));
  }

#if defined(_WIN32)
  // The client's calls against the real APIs, on random data.
  std::mt19937 engine(20261201);
  auto bytes = [&engine](std::size_t count) {
    std::vector<std::uint8_t> data(count);
    for (auto& byte : data) byte = static_cast<std::uint8_t>(engine());
    return data;
  };
  for (int round = 0; round < 64; ++round) {
    const auto secret = bytes(1 + engine() % 64);
    const auto data = bytes(engine() % 300);
    const auto expected = WindowsRc4(secret, data);
    PORT_CHECK(!expected.empty() || data.empty());
    PORT_CHECK(PortRc4(secret, data) == expected);
  }
  const crypto::AesMode modes[] = {crypto::AesMode::Ecb, crypto::AesMode::Cbc, crypto::AesMode::Cfb8};
  for (int round = 0; round < 400; ++round) {
    const auto mode = modes[round % 3];
    const auto key = bytes(round % 7 == 0 ? 32 : 16);
    const auto iv = bytes(16);
    const bool padding = (round / 3) % 2 == 1;
    // Mostly whole blocks; some odd sizes for the error paths (and CFB8).
    const std::size_t inputSize = round % 11 == 0 ? engine() % 70 : 16 * (engine() % 5);
    const auto input = bytes(inputSize);
    // Output exactly the input size, smaller (padding stripped), or empty.
    const std::size_t outputSize = round % 5 == 0 ? 0 : round % 5 == 1 && inputSize >= 16 ? inputSize - 1 - engine() % 15 : inputSize;
    const auto want = WindowsAes(key, mode, iv, input, padding, outputSize);
    const auto got = PortAes(key, mode, iv, input, padding, outputSize);
    const bool ok = want.status == got.status && (want.status < 0 || (want.size == got.size && want.output == got.output &&
                                                                       (mode == crypto::AesMode::Ecb || want.iv == got.iv)));
    if (!ok) {
      std::fprintf(stderr, "AES round %d: mode %d padding %d in %zu out %zu: windows %08x/%u, port %08x/%u\n", round,
                   static_cast<int>(mode), padding ? 1 : 0, inputSize, outputSize, static_cast<unsigned>(want.status), want.size,
                   static_cast<unsigned>(got.status), got.size);
    }
    PORT_CHECK(ok);
  }
  // Padded decrypt of data whose last block holds valid padding, with the
  // output sized to the unpadded length (Archive/GPak.cpp does this).
  for (int round = 0; round < 60; ++round) {
    const auto mode = modes[round % 3];
    const auto key = bytes(16);
    const auto iv = bytes(16);
    const std::size_t plainSize = engine() % 64;
    auto plain = bytes(plainSize);
    const std::uint8_t pad = static_cast<std::uint8_t>(16 - plainSize % 16);
    plain.insert(plain.end(), pad, pad);
    // Encrypt with BCrypt (no padding flag, the data is padded already).
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_KEY_HANDLE handle = nullptr;
    BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_AES_ALGORITHM, nullptr, 0);
    std::vector<UCHAR> secret(key.begin(), key.end());
    BCryptGenerateSymmetricKey(algorithm, &handle, nullptr, 0, secret.data(), 16, 0);
    const wchar_t* name = mode == crypto::AesMode::Ecb   ? BCRYPT_CHAIN_MODE_ECB
                          : mode == crypto::AesMode::Cbc ? BCRYPT_CHAIN_MODE_CBC
                                                         : BCRYPT_CHAIN_MODE_CFB;
    BCryptSetProperty(handle, BCRYPT_CHAINING_MODE, reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(name)),
                      static_cast<ULONG>((std::wcslen(name) + 1) * sizeof(wchar_t)), 0);
    std::vector<UCHAR> cipher(plain.size());
    std::vector<UCHAR> ivCopy(iv.begin(), iv.end());
    ULONG written = 0;
    BCryptEncrypt(handle, plain.data(), static_cast<ULONG>(plain.size()), nullptr, mode == crypto::AesMode::Ecb ? nullptr : ivCopy.data(),
                  mode == crypto::AesMode::Ecb ? 0 : 16, cipher.data(), static_cast<ULONG>(cipher.size()), &written, 0);
    BCryptDestroyKey(handle);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    const std::vector<std::uint8_t> input(cipher.begin(), cipher.end());
    const auto want = WindowsAes(key, mode, iv, input, true, plainSize);
    const auto got = PortAes(key, mode, iv, input, true, plainSize);
    PORT_CHECK(want.status == 0 && want.size == plainSize);
    PORT_CHECK(got.status == want.status && got.size == want.size && got.output == want.output);
  }
#endif

  return port::test::Finish();
}
