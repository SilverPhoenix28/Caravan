// compat/msvc/Msvc1429Random.h must give the same numbers as the MSVC 14.29
// x86 standard library the original client was built with.
//
// Expected values were produced by that library (cl 14.29, x86,
// std::uniform_int_distribution / std::shuffle). The PIN permutations also
// equal rAthena's pincode_decrypt for the same seeds.
#include <cstdint>
#include <random>

#include "TestMain.h"
#include "msvc/Msvc1429Random.h"

namespace msvc = rodecomp::msvc1429;

namespace {

// Same generator as Source/Security/SecondPwdRandom.h.
struct SecondPwdRandom {
  using result_type = unsigned int;
  explicit SecondPwdRandom(unsigned int value) : seed(value) {}
  static constexpr result_type(min)() { return 0; }
  static constexpr result_type(max)() { return 99; }
  result_type operator()() {
    ++count;
    seed = seed * 0x3498 + 0x881234;
    return seed % count;
  }
  unsigned int seed;
  unsigned int count = 1;
};

template <std::size_t N>
bool Distribution(unsigned seed, int low, int high, const int (&expected)[N]) {
  std::mt19937 engine(seed);
  msvc::uniform_int_distribution<int> distribution(low, high);
  for (int value : expected) {
    if (distribution(engine) != value) {
      return false;
    }
  }
  return true;
}

template <class Engine>
bool Shuffle(Engine&& engine, const int (&expected)[10]) {
  int values[10] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
  msvc::shuffle(values, values + 10, std::forward<Engine>(engine));
  for (int index = 0; index < 10; ++index) {
    if (values[index] != expected[index]) {
      return false;
    }
  }
  return true;
}

}  // namespace

int main() {
  // GRF key material: mt19937(9999) with [0, 255] (RandomBytes.cpp) and [1, 254] (GPak.h).
  PORT_CHECK(Distribution(9999, 0, 255,
                          {86, 253, 126, 113, 47, 109, 54, 245, 92, 165, 153, 230, 123, 24, 16, 122, 76, 232, 161, 174, 69, 179, 33, 96,
                           126, 79, 38, 164, 187, 20, 12, 150, 136, 28, 68, 173, 142, 39, 241, 43, 137, 202, 147, 158, 41, 3, 211, 89}));
  PORT_CHECK(Distribution(9999, 1, 254,
                          {97, 148, 205, 186, 80, 14, 71, 224, 147, 188, 54, 167, 84, 93, 3, 49, 71, 221, 96, 201, 208, 202, 30, 95,
                           47, 38, 163, 215, 246, 53, 75, 181, 205, 1, 133, 28, 239, 192, 86, 242, 144, 197, 58, 67, 130, 210, 52, 244}));
  // Ranges whose size is not a power of two (rejection path).
  PORT_CHECK(Distribution(12345, 30, 300, {78, 66, 260, 37, 151, 266, 179, 193, 282, 187, 169, 193, 53, 206, 183, 101}));
  PORT_CHECK(Distribution(777, 0, 61, {23, 31, 9, 12, 57, 23, 45, 33, 15, 40, 45, 19, 60, 40, 36, 55}));

  // Second-password keypad (UIPasswordWnd.cpp).
  PORT_CHECK(Shuffle(SecondPwdRandom(0), {3, 0, 6, 1, 9, 8, 4, 5, 2, 7}));
  PORT_CHECK(Shuffle(SecondPwdRandom(1), {4, 0, 8, 1, 7, 2, 9, 6, 5, 3}));
  PORT_CHECK(Shuffle(SecondPwdRandom(12345), {9, 0, 5, 1, 8, 2, 6, 4, 7, 3}));
  PORT_CHECK(Shuffle(SecondPwdRandom(0xDEADBEEFu), {9, 8, 6, 4, 7, 0, 5, 1, 2, 3}));

  // std::shuffle with an lvalue mt19937.
  std::mt19937 engine(42);
  PORT_CHECK(Shuffle(engine, {9, 0, 2, 6, 7, 8, 1, 4, 3, 5}));

  return port::test::Finish();
}
