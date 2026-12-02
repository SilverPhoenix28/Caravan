// std::uniform_int_distribution and std::shuffle with the exact results of the
// MSVC 14.29 standard library the original client was built with.
//
// The C++ standard fixes the random *engines* (std::mt19937 gives the same
// numbers everywhere) but not the *distributions* or std::shuffle. MSVC 14.29
// maps engine output to a range with std::_Rng_from_urng (bit masking plus
// rejection); newer MSVC STLs and libstdc++ use Lemire's multiply-shift
// method. With the same seed they produce different numbers, and the client
// depends on the 14.29 numbers:
//   - GRF decryption keys come from std::mt19937 + uniform_int_distribution
//     with fixed seeds (Utility/Random/RandomBytes.cpp, Archive/GPak.h);
//   - the second-password keypad is std::shuffle'd with a server-provided seed
//     (UI/Login/UIPasswordWnd.cpp + Security/SecondPwdRandom.h), and the
//     server decodes the PIN by mirroring that permutation.
//
// This header reimplements the 14.29 algorithms (from the MSVC STL sources of
// that release, <xutility>/<random>/<algorithm>) with the x86 integer widths of
// the original build. PortPrelude.h routes the client's spellings to them:
//   - std::uniform_int_distribution is a macro for the class below (the name
//     is used for nothing else in the client);
//   - std::shuffle gets a more constrained overload, which C++20 overload
//     resolution prefers over the library's own (a macro cannot be used: the
//     client has a local variable named `shuffle`).
#pragma once

#include <climits>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <utility>

namespace rodecomp::msvc1429 {

// std::_Rng_from_urng: adapts a URNG to "random integer in [0, index)".
// `Diff` is the requested integer type. As on x86, its unsigned counterpart is
// widened only to the engine's result type, never to 64 bits.
template <class Diff, class Urng>
class RngFromUrng {
 public:
  using Unsigned = std::make_unsigned_t<Diff>;
  using Result = typename Urng::result_type;
  using Udiff = std::conditional_t<(sizeof(Result) < sizeof(Unsigned)), Unsigned, Result>;

  explicit RngFromUrng(Urng& engine) : engine_(engine), bits_(CHAR_BIT * sizeof(Udiff)), mask_(Udiff(-1)) {
    for (; static_cast<Udiff>((Urng::max)() - (Urng::min)()) < mask_; mask_ >>= 1) {
      --bits_;
    }
  }

  Diff operator()(Diff index) {
    for (;;) {
      Udiff value = 0;
      Udiff mask = 0;
      while (mask < Udiff(index - 1)) {
        value <<= bits_ - 1;  // two shifts avoid shifting by the full width
        value <<= 1;
        value |= Bits();
        mask <<= bits_ - 1;
        mask <<= 1;
        mask |= mask_;
      }
      if (value / Udiff(index) < mask / Udiff(index) || mask % Udiff(index) == Udiff(index - 1)) {
        return static_cast<Diff>(value % Udiff(index));
      }
    }
  }

  Udiff AllBits() {
    Udiff value = 0;
    for (std::size_t count = 0; count < CHAR_BIT * sizeof(Udiff); count += bits_) {
      value <<= bits_ - 1;
      value <<= 1;
      value |= Bits();
    }
    return value;
  }

 private:
  Udiff Bits() {
    for (;;) {
      const Udiff value = static_cast<Udiff>(engine_() - (Urng::min)());
      if (value <= mask_) {
        return value;
      }
    }
  }

  Urng& engine_;
  std::size_t bits_;
  Udiff mask_;
};

// std::uniform_int_distribution<T> of MSVC 14.29.
template <class T = int>
class uniform_int_distribution {
 public:
  using result_type = T;

  struct param_type {
    using distribution_type = uniform_int_distribution;
    explicit param_type(T a = 0, T b = (std::numeric_limits<T>::max)()) : a_(a), b_(b) {}
    T a() const { return a_; }
    T b() const { return b_; }
    friend bool operator==(const param_type& left, const param_type& right) { return left.a_ == right.a_ && left.b_ == right.b_; }
    T a_;
    T b_;
  };

  uniform_int_distribution() : uniform_int_distribution(0) {}
  explicit uniform_int_distribution(T a, T b = (std::numeric_limits<T>::max)()) : param_(a, b) {}
  explicit uniform_int_distribution(const param_type& param) : param_(param) {}

  T a() const { return param_.a(); }
  T b() const { return param_.b(); }
  param_type param() const { return param_; }
  void param(const param_type& param) { param_ = param; }
  result_type(min)() const { return param_.a(); }
  result_type(max)() const { return param_.b(); }
  void reset() {}

  template <class Engine>
  result_type operator()(Engine& engine) const {
    return Eval(engine, param_.a(), param_.b());
  }

  template <class Engine>
  result_type operator()(Engine& engine, const param_type& param) const {
    return Eval(engine, param.a(), param.b());
  }

 private:
  using U = std::make_unsigned_t<T>;

  // Maps signed values to unsigned ones (and back) preserving order.
  static U Adjust(U value) {
    if constexpr (std::is_signed_v<T>) {
      const U adjuster = (U(-1) >> 1) + 1;
      return value < adjuster ? static_cast<U>(value + adjuster) : static_cast<U>(value - adjuster);
    } else {
      return value;
    }
  }

  template <class Engine>
  static result_type Eval(Engine& engine, T minimum, T maximum) {
    RngFromUrng<U, Engine> generator(engine);
    const U low = Adjust(U(minimum));
    const U high = Adjust(U(maximum));
    U value;
    if (high - low == U(-1)) {
      value = static_cast<U>(generator.AllBits());
    } else {
      value = static_cast<U>(generator(static_cast<U>(high - low + 1)));
    }
    return T(Adjust(static_cast<U>(value + low)));
  }

  param_type param_;
};

// std::shuffle of MSVC 14.29 (_Random_shuffle1). The difference type is the
// x86 ptrdiff_t (int), as in the original build.
template <class RandomIt, class Urng>
void shuffle(RandomIt first, RandomIt last, Urng&& engine) {
  using Engine = std::remove_reference_t<Urng>;
  using Diff = std::int32_t;
  if (first == last) {
    return;
  }
  RngFromUrng<Diff, Engine> generator(engine);
  RandomIt target = first;
  Diff targetIndex = 1;
  for (; ++target != last; ++targetIndex) {
    const Diff offset = generator(static_cast<Diff>(targetIndex + 1));
    if (offset != targetIndex) {
      using std::swap;
      swap(*target, *(first + offset));
    }
  }
}

}  // namespace rodecomp::msvc1429
