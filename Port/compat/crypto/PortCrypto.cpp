// See PortCrypto.h. Straightforward reference implementations: the client only
// decrypts small blocks (GRF table headers and the first bytes of entries), so
// table-driven speed-ups are not worth their size.
#include "compat/crypto/PortCrypto.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace port::crypto {

// --- MD5 ------------------------------------------------------------------------

namespace {

constexpr std::uint32_t kMd5Sines[64] = {
    0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
    0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
    0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
    0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
    0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
    0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
    0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
    0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};

constexpr int kMd5Shifts[64] = {7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 5, 9,  14, 20, 5, 9,
                                14, 20, 5, 9,  14, 20, 5, 9,  14, 20, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
                                4,  11, 16, 23, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};

std::uint32_t RotateLeft(std::uint32_t value, int shift) {
  return (value << shift) | (value >> (32 - shift));
}

}  // namespace

Md5::Md5() : state_{0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476}, buffer_{} {}

void Md5::Block(const std::uint8_t* block) {
  std::uint32_t words[16];
  for (int index = 0; index < 16; ++index) {
    words[index] = static_cast<std::uint32_t>(block[index * 4]) | (static_cast<std::uint32_t>(block[index * 4 + 1]) << 8) |
                   (static_cast<std::uint32_t>(block[index * 4 + 2]) << 16) |
                   (static_cast<std::uint32_t>(block[index * 4 + 3]) << 24);
  }
  std::uint32_t a = state_[0];
  std::uint32_t b = state_[1];
  std::uint32_t c = state_[2];
  std::uint32_t d = state_[3];
  for (int step = 0; step < 64; ++step) {
    std::uint32_t mixed;
    int word;
    if (step < 16) {
      mixed = (b & c) | (~b & d);
      word = step;
    } else if (step < 32) {
      mixed = (d & b) | (~d & c);
      word = (5 * step + 1) % 16;
    } else if (step < 48) {
      mixed = b ^ c ^ d;
      word = (3 * step + 5) % 16;
    } else {
      mixed = c ^ (b | ~d);
      word = (7 * step) % 16;
    }
    const std::uint32_t next = d;
    d = c;
    c = b;
    b = b + RotateLeft(a + mixed + kMd5Sines[step] + words[word], kMd5Shifts[step]);
    a = next;
  }
  state_[0] += a;
  state_[1] += b;
  state_[2] += c;
  state_[3] += d;
}

void Md5::Update(const std::uint8_t* data, std::size_t size) {
  length_ += size;
  while (size > 0) {
    const std::size_t take = std::min<std::size_t>(64 - buffered_, size);
    std::memcpy(buffer_ + buffered_, data, take);
    buffered_ += take;
    data += take;
    size -= take;
    if (buffered_ == 64) {
      Block(buffer_);
      buffered_ = 0;
    }
  }
}

std::array<std::uint8_t, 16> Md5::Final() {
  const std::uint64_t bits = length_ * 8;
  const std::uint8_t pad = 0x80;
  Update(&pad, 1);
  const std::uint8_t zero = 0;
  while (buffered_ != 56) {
    Update(&zero, 1);
  }
  std::uint8_t lengthBytes[8];
  for (int index = 0; index < 8; ++index) {
    lengthBytes[index] = static_cast<std::uint8_t>(bits >> (8 * index));
  }
  Update(lengthBytes, 8);
  std::array<std::uint8_t, 16> digest{};
  for (int index = 0; index < 16; ++index) {
    digest[index] = static_cast<std::uint8_t>(state_[index / 4] >> (8 * (index % 4)));
  }
  return digest;
}

// --- RC4 ------------------------------------------------------------------------

Rc4::Rc4(std::span<const std::uint8_t> key) {
  for (int index = 0; index < 256; ++index) {
    s_[index] = static_cast<std::uint8_t>(index);
  }
  std::uint8_t j = 0;
  for (int index = 0; index < 256; ++index) {
    j = static_cast<std::uint8_t>(j + s_[index] + (key.empty() ? 0 : key[index % key.size()]));
    std::swap(s_[index], s_[j]);
  }
}

void Rc4::Apply(std::uint8_t* data, std::size_t size) {
  for (std::size_t index = 0; index < size; ++index) {
    i_ = static_cast<std::uint8_t>(i_ + 1);
    j_ = static_cast<std::uint8_t>(j_ + s_[i_]);
    std::swap(s_[i_], s_[j_]);
    data[index] ^= s_[static_cast<std::uint8_t>(s_[i_] + s_[j_])];
  }
}

// --- AES ------------------------------------------------------------------------

namespace {

constexpr std::uint8_t kSbox[256] = {
    0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7, 0xab, 0x76, 0xca, 0x82, 0xc9, 0x7d, 0xfa, 0x59,
    0x47, 0xf0, 0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0, 0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f, 0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1,
    0x71, 0xd8, 0x31, 0x15, 0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07, 0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75, 0x09, 0x83,
    0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0, 0x52, 0x3b, 0xd6, 0xb3, 0x29, 0xe3, 0x2f, 0x84, 0x53, 0xd1, 0x00, 0xed, 0x20, 0xfc, 0xb1, 0x5b,
    0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58, 0xcf, 0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c,
    0x9f, 0xa8, 0x51, 0xa3, 0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5, 0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2, 0xcd, 0x0c, 0x13, 0xec,
    0x5f, 0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73, 0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88, 0x46, 0xee,
    0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb, 0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c, 0xc2, 0xd3, 0xac, 0x62, 0x91, 0x95, 0xe4, 0x79,
    0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a, 0xae, 0x08, 0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6,
    0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a, 0x70, 0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e, 0x61, 0x35, 0x57, 0xb9,
    0x86, 0xc1, 0x1d, 0x9e, 0xe1, 0xf8, 0x98, 0x11, 0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf, 0x8c, 0xa1,
    0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16};

struct InverseSbox {
  std::uint8_t values[256];
  constexpr InverseSbox() : values{} {
    for (int index = 0; index < 256; ++index) {
      values[kSbox[index]] = static_cast<std::uint8_t>(index);
    }
  }
};
constexpr InverseSbox kInverseSbox;

std::uint8_t Times2(std::uint8_t value) {
  return static_cast<std::uint8_t>((value << 1) ^ ((value & 0x80) != 0 ? 0x1b : 0));
}

std::uint8_t Multiply(std::uint8_t value, std::uint8_t factor) {
  std::uint8_t result = 0;
  while (factor != 0) {
    if ((factor & 1) != 0) {
      result ^= value;
    }
    value = Times2(value);
    factor >>= 1;
  }
  return result;
}

void AddRoundKey(std::uint8_t state[16], const std::uint8_t* key) {
  for (int index = 0; index < 16; ++index) {
    state[index] ^= key[index];
  }
}

}  // namespace

bool Aes::SetKey(std::span<const std::uint8_t> key) {
  const int words = static_cast<int>(key.size() / 4);
  if (key.size() != 16 && key.size() != 24 && key.size() != 32) {
    return false;
  }
  rounds_ = words + 6;
  const int total = 4 * (rounds_ + 1);
  std::memcpy(roundKeys_, key.data(), key.size());
  std::uint8_t rcon = 1;
  for (int word = words; word < total; ++word) {
    std::uint8_t temp[4];
    std::memcpy(temp, roundKeys_ + (word - 1) * 4, 4);
    if (word % words == 0) {
      const std::uint8_t first = temp[0];
      temp[0] = static_cast<std::uint8_t>(kSbox[temp[1]] ^ rcon);
      temp[1] = kSbox[temp[2]];
      temp[2] = kSbox[temp[3]];
      temp[3] = kSbox[first];
      rcon = Times2(rcon);
    } else if (words > 6 && word % words == 4) {
      for (std::uint8_t& byte : temp) {
        byte = kSbox[byte];
      }
    }
    for (int index = 0; index < 4; ++index) {
      roundKeys_[word * 4 + index] = static_cast<std::uint8_t>(roundKeys_[(word - words) * 4 + index] ^ temp[index]);
    }
  }
  return true;
}

void Aes::EncryptBlock(const std::uint8_t in[16], std::uint8_t out[16]) const {
  std::uint8_t state[16];
  std::memcpy(state, in, 16);
  AddRoundKey(state, roundKeys_);
  for (int round = 1; round <= rounds_; ++round) {
    // SubBytes + ShiftRows (state is column-major: byte = column * 4 + row).
    std::uint8_t shifted[16];
    for (int column = 0; column < 4; ++column) {
      for (int row = 0; row < 4; ++row) {
        shifted[column * 4 + row] = kSbox[state[((column + row) % 4) * 4 + row]];
      }
    }
    if (round != rounds_) {
      for (int column = 0; column < 4; ++column) {
        std::uint8_t* c = shifted + column * 4;
        const std::uint8_t a0 = c[0], a1 = c[1], a2 = c[2], a3 = c[3];
        c[0] = static_cast<std::uint8_t>(Times2(a0) ^ Times2(a1) ^ a1 ^ a2 ^ a3);
        c[1] = static_cast<std::uint8_t>(a0 ^ Times2(a1) ^ Times2(a2) ^ a2 ^ a3);
        c[2] = static_cast<std::uint8_t>(a0 ^ a1 ^ Times2(a2) ^ Times2(a3) ^ a3);
        c[3] = static_cast<std::uint8_t>(Times2(a0) ^ a0 ^ a1 ^ a2 ^ Times2(a3));
      }
    }
    std::memcpy(state, shifted, 16);
    AddRoundKey(state, roundKeys_ + round * 16);
  }
  std::memcpy(out, state, 16);
}

void Aes::DecryptBlock(const std::uint8_t in[16], std::uint8_t out[16]) const {
  std::uint8_t state[16];
  std::memcpy(state, in, 16);
  AddRoundKey(state, roundKeys_ + rounds_ * 16);
  for (int round = rounds_ - 1; round >= 0; --round) {
    // InvShiftRows + InvSubBytes.
    std::uint8_t shifted[16];
    for (int column = 0; column < 4; ++column) {
      for (int row = 0; row < 4; ++row) {
        shifted[((column + row) % 4) * 4 + row] = kInverseSbox.values[state[column * 4 + row]];
      }
    }
    AddRoundKey(shifted, roundKeys_ + round * 16);
    if (round != 0) {
      for (int column = 0; column < 4; ++column) {
        std::uint8_t* c = shifted + column * 4;
        const std::uint8_t a0 = c[0], a1 = c[1], a2 = c[2], a3 = c[3];
        c[0] = static_cast<std::uint8_t>(Multiply(a0, 14) ^ Multiply(a1, 11) ^ Multiply(a2, 13) ^ Multiply(a3, 9));
        c[1] = static_cast<std::uint8_t>(Multiply(a0, 9) ^ Multiply(a1, 14) ^ Multiply(a2, 11) ^ Multiply(a3, 13));
        c[2] = static_cast<std::uint8_t>(Multiply(a0, 13) ^ Multiply(a1, 9) ^ Multiply(a2, 14) ^ Multiply(a3, 11));
        c[3] = static_cast<std::uint8_t>(Multiply(a0, 11) ^ Multiply(a1, 13) ^ Multiply(a2, 9) ^ Multiply(a3, 14));
      }
    }
    std::memcpy(state, shifted, 16);
  }
  std::memcpy(out, state, 16);
}

std::int32_t AesDecrypt(const Aes& aes, AesMode mode, const std::uint8_t* input, std::size_t inputSize, std::span<std::uint8_t> iv,
                        bool padding, std::uint8_t* output, std::size_t outputSize, std::uint32_t* result) {
  if (result == nullptr) {
    return kStatusInvalidParameter;
  }
  if (mode != AesMode::Ecb && iv.size() != 16) {
    return kStatusInvalidParameter;
  }
  // ECB and CBC work on whole blocks.
  if (mode != AesMode::Cfb8 && inputSize % 16 != 0) {
    return kStatusInvalidBufferSize;
  }
  if (output == nullptr) {
    *result = static_cast<std::uint32_t>(inputSize);
    return kStatusSuccess;
  }
  if (padding) {
    // Observed BCrypt order (Port/tests/CryptoTest.cpp): empty input succeeds;
    // then the output must hold all but the last block, computed in 32-bit
    // unsigned arithmetic (an input under 16 bytes always fails here); then
    // a CFB input that is not whole blocks is a padding error.
    if (inputSize == 0) {
      *result = 0;
      return kStatusSuccess;
    }
    if (outputSize < static_cast<std::uint32_t>(inputSize - 16)) {
      *result = static_cast<std::uint32_t>(inputSize);
      return kStatusBufferTooSmall;
    }
    if (inputSize % 16 != 0) {
      *result = 0;
      return kStatusDataError;
    }
  }

  std::vector<std::uint8_t> plain(inputSize);
  std::uint8_t chain[16] = {};
  if (mode != AesMode::Ecb) {
    std::memcpy(chain, iv.data(), 16);
  }
  switch (mode) {
    case AesMode::Ecb:
      for (std::size_t offset = 0; offset < inputSize; offset += 16) {
        aes.DecryptBlock(input + offset, plain.data() + offset);
      }
      break;
    case AesMode::Cbc:
      for (std::size_t offset = 0; offset < inputSize; offset += 16) {
        std::uint8_t block[16];
        aes.DecryptBlock(input + offset, block);
        for (int index = 0; index < 16; ++index) {
          plain[offset + index] = static_cast<std::uint8_t>(block[index] ^ chain[index]);
        }
        std::memcpy(chain, input + offset, 16);
      }
      break;
    case AesMode::Cfb8:
      for (std::size_t offset = 0; offset < inputSize; ++offset) {
        std::uint8_t keystream[16];
        aes.EncryptBlock(chain, keystream);
        plain[offset] = static_cast<std::uint8_t>(input[offset] ^ keystream[0]);
        std::memmove(chain, chain + 1, 15);
        chain[15] = input[offset];
      }
      break;
  }

  std::size_t plainSize = inputSize;
  if (padding) {
    const std::uint8_t pad = plain[inputSize - 1];
    if (pad == 0 || pad > 16) {
      return kStatusDataError;
    }
    for (std::size_t index = inputSize - pad; index < inputSize; ++index) {
      if (plain[index] != pad) {
        return kStatusDataError;
      }
    }
    plainSize -= pad;
  }
  *result = static_cast<std::uint32_t>(plainSize);
  if (outputSize < plainSize) {
    return kStatusBufferTooSmall;
  }
  std::memcpy(output, plain.data(), plainSize);
  if (mode != AesMode::Ecb) {
    std::memcpy(iv.data(), chain, 16);
  }
  return kStatusSuccess;
}

}  // namespace port::crypto
