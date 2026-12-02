// Granny2 encoding-3 texture decoder; see WaveletTexture.h.
//
// Data layout:
//   4 bytes          (not used by the decoder)
//   per plane (Y, Co, Cg-like planes, then alpha if the image has one):
//     u32 a          size of the arithmetic-coded part
//     u32 b          size of the raw bit part
//     a bytes        arithmetic-coded symbols
//     b bytes        raw bits (signs, escape values), least significant first
// A plane is a four-level wavelet decomposition stored in place: the DC band
// (every 16th sample in both directions) and three detail bands per level,
// interleaved in the full-size plane. The inverse transform runs from the
// coarsest level (strides of 8 rows) to the finest. The first plane also
// carries one flag per row: rows whose high band is entirely zero.
//
// The arithmetics follow the reference exactly (JavaScript number
// semantics): sums are evaluated in 64 bits, `|0` truncations become ToInt32,
// stores into the 16-bit planes wrap.
#include "media/granny/WaveletTexture.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <stdexcept>

namespace port::granny {
namespace {

struct DecodeError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// JavaScript ToInt32 of an integer value.
std::int32_t ToInt32(std::int64_t value) {
  return static_cast<std::int32_t>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(value)));
}

std::uint32_t ReadU32(std::span<const std::uint8_t> data, std::size_t at) {
  std::uint32_t value = 0;
  for (int index = 0; index < 4; ++index) {
    if (at + index < data.size()) {
      value |= static_cast<std::uint32_t>(data[at + index]) << (index * 8);
    }
  }
  return value;
}

std::uint32_t ReverseBits(std::uint32_t value, int count) {
  std::uint32_t result = 0;
  for (int bit = 0; bit < count; ++bit) {
    result = (result << 1) | ((value >> bit) & 1u);
  }
  return result;
}

// Number of bits of `value`, capped at 15 (context index of a magnitude).
std::uint32_t MagnitudeClass(std::uint32_t value) {
  if (value == 0) return 0;
  if (value >= 16384) return 15;
  std::uint32_t bits = 0;
  while (value > 0) {
    ++bits;
    value >>= 1;
  }
  return bits;
}

std::int32_t SignExtend16(std::uint32_t value) {
  return (value & 0x8000u) ? static_cast<std::int32_t>(value | 0xFFFF0000u) : static_cast<std::int32_t>(value);
}

// --- raw bits --------------------------------------------------------------------------

class BitReader {
 public:
  BitReader(std::span<const std::uint8_t> data, std::size_t offset) : data_(data), position_(offset) {}

  std::uint32_t Get1() {
    if (available_ == 0) {
      const std::uint32_t word = ReadU32(data_, position_);
      position_ += 4;
      bits_ = word >> 1;
      available_ = 31;
      return word & 1u;
    }
    const std::uint32_t value = bits_ & 1u;
    bits_ >>= 1;
    --available_;
    return value;
  }

  std::uint32_t Get(int count) {
    const std::uint32_t mask = count == 32 ? 0xFFFFFFFFu : ((1u << count) - 1u);
    if (available_ < count) {
      const std::uint32_t word = ReadU32(data_, position_);
      position_ += 4;
      const std::uint32_t value = (bits_ | (available_ < 32 ? (word << available_) : 0u)) & mask;
      const int shift = count - available_;
      bits_ = shift >= 32 ? 0u : (word >> shift);
      available_ = available_ + 32 - count;
      return value;
    }
    const std::uint32_t value = bits_ & mask;
    bits_ = count >= 32 ? 0u : (bits_ >> count);
    available_ -= count;
    return value;
  }

 private:
  std::span<const std::uint8_t> data_;
  std::size_t position_;
  std::uint32_t bits_ = 0;
  int available_ = 0;
};

// --- arithmetic decoder ----------------------------------------------------------------

class ArithmeticDecoder {
 public:
  ArithmeticDecoder(std::span<const std::uint8_t> data, std::size_t offset) : data_(data), position_(offset + 4) {
    const std::uint32_t word = ReadU32(data, offset);
    accumulator_ = (word >> 31) & 1u;
    available_ = 1;
    target_ = ReverseBits(word & 0x7FFFFFFFu, 31);
  }

  // Cumulative count the target falls on, clamped to total - 1.
  std::uint32_t GetCount(std::uint32_t total) const {
    const std::uint64_t range = static_cast<std::uint32_t>(high_ - low_ + 1);
    const std::uint64_t offset = static_cast<std::uint32_t>(target_ - low_ + 1);
    std::uint32_t value = static_cast<std::uint32_t>((offset * total - 1) / range);
    if (value >= total) value = total - 1;
    return value;
  }

  void Remove(std::uint32_t start, std::uint32_t count, std::uint32_t total) {
    const std::uint64_t range = static_cast<std::uint32_t>(high_ - low_ + 1);
    const std::uint64_t upper = range * (static_cast<std::uint64_t>(start) + count) / total;
    const std::uint64_t lower = range * start / total;
    const std::uint32_t low = low_;
    high_ = static_cast<std::uint32_t>(low + upper - 1);
    low_ = static_cast<std::uint32_t>(low + lower);
    Normalize();
  }

  std::uint32_t GetValue(std::uint32_t total) {
    const std::uint32_t value = GetCount(total);
    Remove(value, 1, total);
    return value;
  }

 private:
  std::uint32_t ReadBits(int count) {
    std::uint32_t value;
    if (available_ < count) {
      const std::uint32_t word = ReadU32(data_, position_);
      const std::uint32_t combined = available_ == 0 ? word : ((word << available_) | accumulator_);
      accumulator_ = word >> (count - available_);
      available_ = available_ + 32 - count;
      position_ += 4;
      value = combined & ((1u << count) - 1u);
    } else {
      value = accumulator_ & ((1u << count) - 1u);
      accumulator_ >>= count;
      available_ -= count;
    }
    if (count == 8) return ReverseBits(value, 8);
    if (count == 4) return ReverseBits(value, 4);
    return value;
  }

  void Normalize() {
    std::uint32_t high = high_;
    std::uint32_t low = low_;
    std::uint32_t target = target_;
    std::uint32_t difference = low ^ high;
    if ((difference & 0x40000000u) == 0) {
      while ((difference & 0x7F800000u) == 0) {
        high = ((high << 8) | 0xFFu) & 0x7FFFFFFFu;
        low = (low << 8) & 0x7FFFFFFFu;
        target = ((target << 8) | ReadBits(8)) & 0x7FFFFFFFu;
        difference = low ^ high;
      }
      if ((difference & 0x78000000u) == 0) {
        high = ((high << 4) | 0xFu) & 0x7FFFFFFFu;
        low = (low << 4) & 0x7FFFFFFFu;
        target = ((target << 4) | ReadBits(4)) & 0x7FFFFFFFu;
        difference = low ^ high;
      }
      while ((difference & 0x40000000u) == 0) {
        high = ((high << 1) | 1u) & 0x7FFFFFFFu;
        low = (low << 1) & 0x7FFFFFFFu;
        target = ((target << 1) | ReadBits(1)) & 0x7FFFFFFFu;
        difference = low ^ high;
      }
    }
    if ((low & 0x20000000u) != 0) {
      while ((high & 0x20000000u) == 0) {
        low = ((low & 0x1FFFFFFFu) << 1) & 0x7FFFFFFFu;
        high = ((high << 1) | 0x40000001u) & 0x7FFFFFFFu;
        target ^= 0x20000000u;
        target = ((target << 1) | ReadBits(1)) & 0x7FFFFFFFu;
        if ((low & 0x20000000u) == 0) break;
      }
    }
    high_ = high;
    low_ = low;
    target_ = target;
  }

  std::span<const std::uint8_t> data_;
  std::size_t position_;
  std::uint32_t accumulator_ = 0;
  int available_ = 0;
  std::uint32_t high_ = 0x7FFFFFFFu;
  std::uint32_t low_ = 0;
  std::uint32_t target_ = 0;
};

// --- adaptive model --------------------------------------------------------------------
// Like Oodle0's, but the totals are updated as pairs of 16-bit counters
// packed into 32-bit words (carries from the low counter reach the high one).

struct Symbol {
  bool escape = false;
  std::uint32_t value = 0;  // the value, or the new slot for an escape
};

class AdaptiveModel {
 public:
  explicit AdaptiveModel(std::uint32_t uniqueCount) : unique_(uniqueCount) {
    if (uniqueCount > 8192) {
      throw DecodeError("alphabet too large");
    }
    const std::size_t capacity = (uniqueCount + 5) & ~3u;
    counts_.assign(capacity, 0);
    values_.assign(capacity, 0);
    ChooseBins(uniqueCount + 1);
    Add(0, 0x30003u);
  }

  Symbol Decode(ArithmeticDecoder& decoder) {
    if (totals_[15] >= 16384) {
      Rescale();
    }
    const std::uint32_t total = totals_[15];
    std::uint32_t cumulative = 0;
    const std::uint32_t slot = Find(decoder.GetCount(total), cumulative);
    decoder.Remove(cumulative, counts_[slot], total);
    counts_[slot] = static_cast<std::uint16_t>(counts_[slot] + 1);
    if (slot != 0) {
      return Symbol{false, values_[slot]};
    }
    length_ = static_cast<std::uint16_t>(length_ + 1);
    if (length_ >= counts_.size()) {
      throw DecodeError("escape beyond model capacity");
    }
    Add(length_, 0x20002u);
    if (length_ == unique_) {
      const std::uint32_t escape = counts_[0];
      const std::uint32_t low = (0u - escape) & 0xFFFFu;
      const std::uint32_t high = (0u - escape - 1u) & 0xFFFFu;
      Add(0, (high << 16) | low);
    }
    return Symbol{true, length_};
  }

  void SetEscaped(std::uint32_t slot, std::uint32_t value) { values_[slot] = static_cast<std::uint16_t>(value); }

 private:
  void ChooseBins(std::uint32_t symbols) {
    if (symbols < 6) {
      binSize_ = 0;
      shift_ = 15;
      boundary_ = 0;
      return;
    }
    int bestShift = 0;
    std::uint32_t best = 0xFFFFFFFFu;
    for (int shift = 0; shift < 16; ++shift) {
      const std::uint32_t size = 1u << shift;
      std::uint32_t bins = (size + symbols - 1) / size;
      if (bins > 16) bins = 16;
      std::uint32_t last = symbols - (bins - 1) * size;
      if (last < size) last = size;
      if (last < best) {
        bestShift = shift;
        best = last;
      }
      if (size > symbols) break;
    }
    binSize_ = (1u << bestShift) & 0xFFFFu;
    shift_ = bestShift & 0xFF;
    boundary_ = (15 * binSize_) & 0xFFFFu;
  }

  std::uint32_t BinOf(std::uint32_t slot) const { return slot >= boundary_ ? 15 : (slot >> shift_); }

  // Adds the low half of `packed` to the slot's count and both halves to the
  // totals from the slot's bin on, pairwise.
  void Add(std::uint32_t slot, std::uint32_t packed) {
    const std::uint32_t low = packed & 0xFFFFu;
    if (slot >= boundary_) {
      totals_[15] = static_cast<std::uint16_t>(totals_[15] + low);
      counts_[slot] = static_cast<std::uint16_t>(counts_[slot] + low);
      return;
    }
    std::uint32_t bin = slot >> shift_;
    if (bin & 1u) {
      totals_[bin] = static_cast<std::uint16_t>(totals_[bin] + low);
      ++bin;
    }
    bin >>= 1;
    for (std::uint32_t pair = bin; pair <= 7; ++pair) {
      const std::uint32_t index = pair * 2;
      const std::uint32_t word = (static_cast<std::uint32_t>(totals_[index + 1]) << 16 | totals_[index]) + packed;
      totals_[index] = static_cast<std::uint16_t>(word & 0xFFFFu);
      totals_[index + 1] = static_cast<std::uint16_t>(word >> 16);
    }
    counts_[slot] = static_cast<std::uint16_t>(counts_[slot] + low);
  }

  // Finds the slot of `target` and increments the totals of its bin on.
  std::uint32_t Find(std::uint32_t target, std::uint32_t& cumulative) {
    std::uint32_t bin = 0;
    std::uint32_t base = 0;
    if (target >= totals_[7]) {
      base = totals_[7];
      bin = 8;
    }
    if (target >= totals_[bin + 3]) {
      base = totals_[bin + 3];
      bin += 4;
    }
    if (target >= totals_[bin + 1]) {
      base = totals_[bin + 1];
      bin += 2;
    }
    if (target >= totals_[bin]) {
      base = totals_[bin];
      bin += 1;
    }
    for (std::uint32_t index = bin; index < 16; ++index) {
      totals_[index] = static_cast<std::uint16_t>(totals_[index] + 1);
    }
    std::uint32_t slot = bin * binSize_;
    std::uint32_t sum = base;
    const std::uint32_t end = std::min<std::uint32_t>(static_cast<std::uint32_t>(counts_.size()), unique_ + 1);
    while (slot < end) {
      const std::uint32_t next = (sum + counts_[slot]) & 0xFFFFu;
      if (target < next) {
        cumulative = sum;
        return slot;
      }
      sum = next;
      ++slot;
    }
    cumulative = sum;
    return std::min(slot > 0 ? slot - 1 : 0, unique_);
  }

  void Rescale() {
    ChooseBins(length_ + 1u);
    std::array<std::uint32_t, 16> bins{};
    counts_[0] = static_cast<std::uint16_t>(counts_[0] >> 1);
    bins[BinOf(0)] = counts_[0];
    std::uint32_t largest = 0;
    std::uint32_t largestSlot = 0;
    std::uint32_t slot = 1;
    while (slot <= length_) {
      while (counts_[slot] <= 1) {
        if (slot >= length_) {
          counts_[slot] = 0;
          length_ = static_cast<std::uint16_t>(length_ - 1);
          break;
        }
        counts_[slot] = counts_[length_];
        counts_[length_] = 0;
        values_[slot] = values_[length_];
        length_ = static_cast<std::uint16_t>(length_ - 1);
      }
      if (slot > length_) break;
      counts_[slot] = static_cast<std::uint16_t>(counts_[slot] >> 1);
      const std::uint32_t count = counts_[slot];
      if (count > largest) {
        largest = count;
        largestSlot = slot;
      }
      bins[BinOf(slot)] += count;
      ++slot;
    }
    if (largest > 0) {
      std::uint32_t top = length_ >= boundary_ ? boundary_ : ((static_cast<std::uint32_t>(length_) >> shift_) << shift_);
      if (top == 0) top = 1;
      if (largestSlot != top) {
        const std::uint32_t displaced = counts_[top];
        const std::uint32_t moved = counts_[largestSlot];
        const std::uint32_t delta = moved - displaced;
        bins[BinOf(top)] += delta;
        bins[BinOf(largestSlot)] -= delta;
        counts_[top] = static_cast<std::uint16_t>(moved);
        counts_[largestSlot] = static_cast<std::uint16_t>(displaced);
        std::swap(values_[top], values_[largestSlot]);
      }
    }
    if (length_ != unique_ && counts_[0] == 0) {
      counts_[0] = 2;
      bins[BinOf(0)] += 2;
    }
    std::uint32_t running = 0;
    for (int bin = 0; bin < 16; ++bin) {
      running = (running + bins[bin]) & 0xFFFFu;
      totals_[bin] = static_cast<std::uint16_t>(running);
    }
  }

  std::uint32_t unique_;
  std::array<std::uint16_t, 16> totals_{};
  std::vector<std::uint16_t> counts_;
  std::vector<std::uint16_t> values_;
  std::uint16_t length_ = 0;
  std::uint32_t binSize_ = 0;
  std::uint32_t shift_ = 0;
  std::uint32_t boundary_ = 0;
};

// Decodes a symbol; escapes take their value from the arithmetic decoder.
std::int32_t DecodeArith(AdaptiveModel& model, ArithmeticDecoder& decoder, std::uint32_t escapeRange) {
  const Symbol symbol = model.Decode(decoder);
  if (!symbol.escape) {
    return static_cast<std::int32_t>(symbol.value);
  }
  const std::uint32_t value = decoder.GetValue(escapeRange);
  model.SetEscaped(symbol.value, value);
  return static_cast<std::int32_t>(value);
}

// Decodes a symbol; escapes take their value from `bits` raw bits.
std::int32_t DecodeRaw(AdaptiveModel& model, ArithmeticDecoder& decoder, BitReader& reader, int bits) {
  const Symbol symbol = model.Decode(decoder);
  if (!symbol.escape) {
    return static_cast<std::int32_t>(symbol.value);
  }
  const std::uint32_t value = reader.Get(bits);
  model.SetEscaped(symbol.value, value);
  return static_cast<std::int32_t>(value);
}

std::int32_t ApplySign(std::int32_t value, BitReader& reader) {
  if (value == 0) return 0;
  const std::int32_t mask = -static_cast<std::int32_t>(reader.Get1());
  return (value ^ mask) - mask;
}

// --- planes ------------------------------------------------------------------------------

class Plane {
 public:
  explicit Plane(std::size_t size) : samples_(size, 0) {}
  std::int16_t Get(std::int64_t index) const {
    return index >= 0 && static_cast<std::size_t>(index) < samples_.size() ? samples_[static_cast<std::size_t>(index)] : 0;
  }
  void Set(std::int64_t index, std::int64_t value) {
    if (index >= 0 && static_cast<std::size_t>(index) < samples_.size()) {
      samples_[static_cast<std::size_t>(index)] = static_cast<std::int16_t>(ToInt32(value));
    }
  }
  std::vector<std::int16_t>& Samples() { return samples_; }

 private:
  std::vector<std::int16_t> samples_;
};

void Fill(Plane& plane, std::int64_t start, std::int64_t stride, std::int32_t width, std::int32_t height, std::int32_t value) {
  std::int64_t at = start;
  for (std::int32_t row = 0; row < height; ++row) {
    for (std::int32_t column = 0; column < width; ++column) {
      plane.Set(at++, value);
    }
    at += stride - width;
  }
}

constexpr std::int32_t kLiteralRuns[4] = {128, 256, 512, 1024};
constexpr std::int32_t kZeroRuns[4] = {512, 1024, 2048, 3072};

// DC band: DPCM against the left / upper / averaged neighbours.
void DecodeDcBand(ArithmeticDecoder& decoder, BitReader& reader, Plane& plane, std::int64_t at, std::int64_t stride, std::int32_t width,
                  std::int32_t height) {
  if (reader.Get1()) {
    Fill(plane, at, stride, width, height, SignExtend16(reader.Get(16)));
    return;
  }
  const std::uint32_t maximum = reader.Get(16);
  const std::uint32_t range = maximum + 1;
  AdaptiveModel model(range);
  const std::int64_t skip = stride - width;
  std::int32_t previous = SignExtend16(reader.Get(16));
  plane.Set(at++, previous);
  const auto next = [&] { return ApplySign(DecodeArith(model, decoder, range), reader); };
  for (std::int32_t column = 0; column < width - 1; ++column) {
    previous = ToInt32(static_cast<std::int64_t>(next()) + previous);
    plane.Set(at++, previous);
  }
  for (std::int32_t row = 0; row < height - 1; ++row) {
    at += skip;
    std::int64_t above = at - stride;
    previous = ToInt32(static_cast<std::int64_t>(next()) + plane.Get(above));
    plane.Set(at++, previous);
    ++above;
    for (std::int32_t column = 0; column < width - 1; ++column) {
      const std::int32_t delta = next();
      const std::int32_t average = ToInt32((static_cast<std::int64_t>(previous) + plane.Get(above)) / 2);
      previous = ToInt32(static_cast<std::int64_t>(delta) + average);
      plane.Set(at++, previous);
      ++above;
    }
  }
}

// Detail band: run lengths of coded and zero coefficients, coefficients
// coded in a context chosen from the neighbours' magnitudes.
void DecodeHighBand(ArithmeticDecoder& decoder, BitReader& reader, Plane& plane, std::int64_t at, std::int64_t stride, std::int32_t width,
                    std::int32_t height) {
  const std::int32_t scale = static_cast<std::int32_t>(reader.Get(16));
  if (reader.Get1()) {
    Fill(plane, at, stride, width, height, ToInt32(static_cast<std::int64_t>(SignExtend16(reader.Get(16))) * scale));
    return;
  }
  const std::uint32_t maximum = reader.Get(16);
  const std::uint32_t range = maximum + 1;
  const std::uint32_t contextCount =
      MagnitudeClass(static_cast<std::uint32_t>(static_cast<std::uint64_t>(maximum) * static_cast<std::uint32_t>(scale))) + 1;
  std::vector<AdaptiveModel> contexts;
  contexts.reserve(contextCount);
  for (std::uint32_t index = 0; index < contextCount; ++index) {
    contexts.emplace_back(range);
  }
  AdaptiveModel literalRuns(64);
  AdaptiveModel zeroRuns(256);
  const std::int64_t skip = stride - width;
  std::int32_t rowsLeft = height;

  const auto coefficient = [&](std::uint32_t context) {
    if (context >= contexts.size()) {
      throw DecodeError("context out of range");
    }
    std::int32_t value = ApplySign(DecodeArith(contexts[context], decoder, range), reader);
    if (value != 0) {
      value = ToInt32(static_cast<std::int64_t>(value) * scale);
    }
    return value;
  };

  // The first coefficient is a uniform value, not a model symbol.
  std::int32_t current = static_cast<std::int32_t>(decoder.GetValue(range));
  if (current != 0) {
    current = ApplySign(current, reader);
    current = ToInt32(static_cast<std::int64_t>(current) * scale);
  }
  plane.Set(at, current);
  std::int32_t left = current;    // D
  std::int32_t upLeft = current;  // O
  std::int32_t up = current;      // E
  std::int64_t above = at;
  ++at;

  std::int32_t columnsLeft;
  bool narrow = false;
  if (width == 1) {
    // Single-column bands start the next row right away.
    narrow = true;
    if (--rowsLeft == 0) return;
    columnsLeft = width;
    at += skip;
    above = at - stride;
    up = plane.Get(above++);
    left = up;
    upLeft = up;
  } else {
    columnsLeft = width - 1;
  }

  std::int32_t idle = 0;
  for (;;) {
    std::int32_t literals = DecodeRaw(literalRuns, decoder, reader, 6);
    if (literals >= 60) literals = kLiteralRuns[literals - 60];
    std::int32_t zeros = DecodeRaw(zeroRuns, decoder, reader, 8);
    if (zeros >= 252) {
      zeros = kZeroRuns[zeros - 252] + 3 - 1;
    } else if (zeros != 0) {
      zeros += 2;
    }
    if (literals == 0 && zeros == 0) {
      if (++idle > 64) throw DecodeError("stuck high band");
    } else {
      idle = 0;
    }

    while (literals > 0) {
      if (columnsLeft <= 1) {
        if (columnsLeft != 0) {
          std::uint32_t context;
          if (narrow) {
            const std::int64_t sum = std::llabs(static_cast<std::int64_t>(upLeft) * 2) + std::llabs(left) + std::llabs(up);
            context = MagnitudeClass(static_cast<std::uint32_t>(ToInt32(ToInt32(sum) / 4)));
          } else {
            const std::int64_t doubled = ToInt32(static_cast<std::int64_t>(upLeft) * 2);
            const std::uint32_t sum = static_cast<std::uint32_t>(std::llabs(doubled) + std::llabs(left) + std::llabs(up));
            context = MagnitudeClass(sum / 4);
          }
          plane.Set(at++, coefficient(context));
          --literals;
        }
        if (--rowsLeft == 0) return;
        columnsLeft = width;
        at += skip;
        above = at - stride;
        up = plane.Get(above++);
        left = up;
        upLeft = up;
      } else {
        const std::int32_t aboveRight = plane.Get(above);
        const std::uint32_t sum =
            static_cast<std::uint32_t>(std::llabs(upLeft) + std::llabs(left) + std::llabs(up) + std::llabs(aboveRight));
        const std::int32_t value = coefficient(MagnitudeClass(sum / 4));
        plane.Set(at, value);
        left = up;
        up = aboveRight;
        upLeft = value;
        ++at;
        ++above;
        --columnsLeft;
        --literals;
      }
    }

    while (zeros > 0) {
      if (zeros >= columnsLeft) {
        zeros -= columnsLeft;
        above += columnsLeft;
        while (columnsLeft-- > 0) plane.Set(at++, 0);
        if (--rowsLeft == 0) return;
        columnsLeft = width;
        at += skip;
        above = at - stride;
        up = plane.Get(above++);
        left = up;
        upLeft = up;
      } else {
        columnsLeft -= zeros;
        above += zeros;
        do {
          plane.Set(at++, 0);
        } while (--zeros > 0);
        upLeft = 0;
        up = plane.Get(above - 1);
        left = plane.Get(above - 2);
      }
    }
  }
}

void DecodeRowFlags(ArithmeticDecoder& decoder, std::vector<std::uint8_t>& flags, std::int32_t rows) {
  const std::uint32_t threshold = decoder.GetValue(static_cast<std::uint32_t>(rows) + 1);
  for (std::int32_t row = 0; row < rows; ++row) {
    if (decoder.GetCount(static_cast<std::uint32_t>(rows)) >= threshold) {
      flags[row] = 1;
      decoder.Remove(threshold, static_cast<std::uint32_t>(rows) - threshold, static_cast<std::uint32_t>(rows));
    } else {
      flags[row] = 0;
      decoder.Remove(0, threshold, static_cast<std::uint32_t>(rows));
    }
  }
}

// Decodes one plane's coefficients. Returns the bytes consumed.
std::size_t DecodePlane(std::span<const std::uint8_t> data, std::size_t offset, Plane& plane, std::int32_t width, std::int32_t height,
                        std::vector<std::uint8_t>* flags) {
  const std::uint32_t arithmeticSize = ReadU32(data, offset);
  ArithmeticDecoder decoder(data, offset + 8);
  BitReader reader(data, offset + 8 + arithmeticSize);
  const std::int64_t w = width;
  DecodeDcBand(decoder, reader, plane, 0, w * 16, width >> 4, height >> 4);
  // Level by level from the coarsest: horizontal, vertical, diagonal details.
  for (int level = 4; level >= 1; --level) {
    const std::int64_t stride = w << level;              // 16w, 8w, 4w, 2w
    const std::int64_t column = w >> level;              // offset of the right half
    const std::int64_t row = (w << level) / 2;           // offset of the lower half
    const std::int32_t bandWidth = width >> level;
    const std::int32_t bandHeight = height >> level;
    DecodeHighBand(decoder, reader, plane, column, stride, bandWidth, bandHeight);
    DecodeHighBand(decoder, reader, plane, row, stride, bandWidth, bandHeight);
    DecodeHighBand(decoder, reader, plane, column + row, stride, bandWidth, bandHeight);
  }
  if (flags != nullptr) {
    DecodeRowFlags(decoder, *flags, height);
  }
  return static_cast<std::size_t>(arithmeticSize) + ReadU32(data, offset + 4) + 8;
}

// --- inverse wavelet ---------------------------------------------------------------------
// Synthesis filters (16.16 fixed point, rounded to nearest).

std::int32_t RoundFixed(std::int64_t value) {
  const std::int32_t sign = ToInt32(value) >> 31;
  const std::int64_t biased = value + (32767 ^ sign);
  return ToInt32(biased / 65536);
}

std::int64_t I32(std::int64_t value) {
  return ToInt32(value);
}

std::int32_t EvenSample(std::int64_t l0, std::int64_t l1, std::int64_t l2, std::int64_t h0, std::int64_t h1, std::int64_t h2,
                        std::int64_t h3) {
  return RoundFixed(l1 * 51674 - I32((l0 + l2) * 2667) - I32((h0 + h3) * 1563) + I32((h1 + h2) * 24733));
}

std::int32_t OddSample(std::int64_t l0, std::int64_t l1, std::int64_t l2, std::int64_t l3, std::int64_t h0, std::int64_t h1,
                       std::int64_t h2, std::int64_t h3, std::int64_t h4) {
  return RoundFixed(I32((l1 + l2) * 27400) - I32((l0 + l3) * 4230) - I32(h2 * 55882) - I32((h0 + h4) * 2479) + I32((h1 + h3) * 7250));
}

std::int32_t EvenLowOnly(std::int64_t l0, std::int64_t l1, std::int64_t l2) {
  return RoundFixed(l1 * 51674 - I32((l0 + l2) * 2667));
}

std::int32_t OddLowOnly(std::int64_t l0, std::int64_t l1, std::int64_t l2, std::int64_t l3) {
  return RoundFixed(I32((l1 + l2) * 27400) - I32((l0 + l3) * 4230));
}

std::int32_t HalveRounded(std::int32_t value) {
  return ToInt32((static_cast<std::int64_t>(value) + (1 ^ (value >> 31))) / 2);
}

// Horizontal synthesis, long filter (band width >= 16): rows `start` ..
// `start + rows` of `source` (low half then high half) into `target`.
void HorizontalLong(Plane& target, std::int64_t targetStride, const Plane& source, std::int64_t sourceStride, std::int32_t width,
                    const std::vector<std::uint8_t>* flags, std::int32_t start, std::int32_t rows) {
  const std::int32_t half = width >> 1;
  std::int64_t targetRow = start * targetStride;
  std::int64_t lowRow = start * sourceStride;
  std::int64_t highRow = start * sourceStride + half;
  std::int32_t flagRow = start;
  std::array<std::int32_t, 8> low{};
  std::array<std::int32_t, 8> high{};
  for (std::int32_t row = 0; row < rows; ++row) {
    std::int64_t direction = 1;
    std::int64_t out = targetRow;
    std::int64_t l = lowRow;
    std::int64_t h = highRow;
    const std::int64_t lowEnd = lowRow + half;
    low[1] = source.Get(l + 0);
    low[0] = low[2] = source.Get(l + 1);
    for (int index = 3; index <= 6; ++index) low[index] = source.Get(l + index - 1);
    l += 6;
    for (int index = 2; index <= 7; ++index) high[index] = source.Get(h + index - 2);
    high[0] = high[3];
    high[1] = high[2];
    h += 6;
    const bool full = flags == nullptr || (flagRow >= 0 && static_cast<std::size_t>(flagRow) < flags->size() && (*flags)[flagRow] != 0);
    std::int32_t groups = half < 8 ? 0 : (half - 8) / 4;
    if (full) {
      while (groups-- > 0) {
        for (int pair = 0; pair < 4; ++pair) {
          target.Set(out + pair * 2, EvenSample(low[pair], low[pair + 1], low[pair + 2], high[pair], high[pair + 1], high[pair + 2],
                                                high[pair + 3]));
          target.Set(out + pair * 2 + 1, OddSample(low[pair], low[pair + 1], low[pair + 2], low[pair + 3], high[pair], high[pair + 1],
                                                   high[pair + 2], high[pair + 3], high[pair + 4]));
        }
        out += 8;
        low[0] = low[4];
        low[1] = low[5];
        low[2] = low[6];
        for (int index = 0; index < 4; ++index) low[3 + index] = source.Get(l + index);
        for (int index = 0; index < 4; ++index) high[index] = high[4 + index];
        for (int index = 0; index < 4; ++index) high[4 + index] = source.Get(h + index);
        l += 4;
        h += 4;
      }
      std::int32_t tail = half < 8 ? half : (half & 3) + 8;
      while (tail-- > 0) {
        if (l == lowEnd) {
          l -= direction;
          h -= direction + direction;
          direction = -direction;
        }
        target.Set(out + 0, EvenSample(low[0], low[1], low[2], high[0], high[1], high[2], high[3]));
        target.Set(out + 1, OddSample(low[0], low[1], low[2], low[3], high[0], high[1], high[2], high[3], high[4]));
        out += 2;
        for (int index = 0; index < 6; ++index) low[index] = low[index + 1];
        low[6] = source.Get(l);
        for (int index = 0; index < 7; ++index) high[index] = high[index + 1];
        high[7] = source.Get(h);
        l += direction;
        h += direction;
      }
    } else {
      while (groups-- > 0) {
        for (int pair = 0; pair < 4; ++pair) {
          target.Set(out + pair * 2, EvenLowOnly(low[pair], low[pair + 1], low[pair + 2]));
          target.Set(out + pair * 2 + 1, OddLowOnly(low[pair], low[pair + 1], low[pair + 2], low[pair + 3]));
        }
        out += 8;
        low[0] = low[4];
        low[1] = low[5];
        low[2] = low[6];
        for (int index = 0; index < 4; ++index) low[3 + index] = source.Get(l + index);
        l += 4;
      }
      std::int32_t tail = half < 8 ? half : (half & 3) + 8;
      while (tail-- > 0) {
        if (l == lowEnd) {
          --l;
          direction = -1;
        }
        target.Set(out + 0, EvenLowOnly(low[0], low[1], low[2]));
        target.Set(out + 1, OddLowOnly(low[0], low[1], low[2], low[3]));
        out += 2;
        for (int index = 0; index < 6; ++index) low[index] = low[index + 1];
        low[6] = source.Get(l);
        l += direction;
      }
    }
    targetRow += targetStride;
    lowRow += sourceStride;
    highRow += sourceStride;
    ++flagRow;
  }
}

// Horizontal synthesis, short filter (band width < 16).
void HorizontalShort(Plane& target, std::int64_t targetStride, const Plane& source, std::int64_t sourceStride, std::int32_t width,
                     const std::vector<std::uint8_t>* flags, std::int32_t start, std::int32_t rows) {
  const std::int32_t half = width >> 1;
  std::int64_t targetRow = start * targetStride;
  std::int64_t lowRow = start * sourceStride;
  std::int64_t highRow = start * sourceStride + half;
  std::int32_t flagRow = start;
  for (std::int32_t row = 0; row < rows; ++row) {
    std::int64_t out = targetRow;
    std::int64_t l = lowRow;
    std::int64_t h = highRow;
    const bool full = flags == nullptr || (flagRow >= 0 && static_cast<std::size_t>(flagRow) < flags->size() && (*flags)[flagRow] != 0);
    for (std::int32_t pair = 0; pair < half; ++pair) {
      if (full) {
        const std::int32_t a = source.Get(l);
        const std::int32_t b = source.Get(h);
        target.Set(out + 0, HalveRounded(ToInt32(static_cast<std::int64_t>(a) * 2 + b)));
        target.Set(out + 1, HalveRounded(ToInt32(static_cast<std::int64_t>(a) * 2 - b)));
        ++h;
      } else {
        const std::int32_t a = source.Get(l);
        target.Set(out + 0, a);
        target.Set(out + 1, a);
      }
      out += 2;
      ++l;
    }
    targetRow += targetStride;
    lowRow += sourceStride;
    highRow += sourceStride;
    ++flagRow;
  }
}

// Vertical synthesis, long filter (band height >= 16): output rows
// 2 * (first / 2) ... from the interleaved low (even) / high (odd) rows of
// `source`, `count` rows at a time.
void VerticalLong(Plane& target, std::int64_t targetStride, const Plane& source, std::int64_t sourceStride, std::int32_t width,
                  std::int32_t height, std::int32_t first, std::int32_t count) {
  const std::int32_t pairs = count >> 1;
  const std::int64_t targetStart = first * targetStride;
  std::int64_t lowStart = 0;
  std::int64_t highStart = sourceStride;
  const std::int64_t end = sourceStride * height;
  const std::int64_t step0 = sourceStride * 2;
  if (first != 0) {
    lowStart += (first / 2 - 1) * step0;
    highStart += (first / 2 - 2) * step0;
  }
  // Windows of 4 low and 5 high rows (x 4 columns); 21 rows of room as in
  // the reference (the wrap-around below never triggers for count <= 12).
  std::array<std::int32_t, 84> low{};
  std::array<std::int32_t, 88> high{};
  std::int64_t column = 0;
  const std::int32_t groups = width / 4;
  for (std::int32_t group = 0; group < groups; ++group) {
    std::int64_t step = step0;
    std::int64_t out = targetStart + column;
    std::int64_t l = lowStart + column;
    std::int64_t h = highStart + column;
    const std::int64_t lowEnd = end + column;
    const auto loadRow = [&](auto& window, int row, std::int64_t from) {
      for (int index = 0; index < 4; ++index) window[row * 4 + index] = source.Get(from + index);
    };
    if (first != 0) {
      for (int row = 0; row < 4; ++row, l += step) loadRow(low, row, l);
      for (int row = 0; row < 5; ++row, h += step) loadRow(high, row, h);
    } else {
      loadRow(low, 1, l);
      l += step;
      loadRow(low, 0, l);
      loadRow(low, 2, l);
      l += step;
      loadRow(low, 3, l);
      l += step;
      loadRow(high, 1, h);
      loadRow(high, 2, h);
      h += step;
      loadRow(high, 0, h);
      loadRow(high, 3, h);
      h += step;
      loadRow(high, 4, h);
      h += step;
    }
    std::int32_t lowRow = 0;
    std::int32_t highRow = 0;
    for (std::int32_t pair = 0; pair < pairs; ++pair) {
      if (l == lowEnd) {
        l -= step;
        h -= step + step;
        step = -step;
      }
      for (int index = 0; index < 4; ++index) {
        const auto lw = [&](int row) { return static_cast<std::int64_t>(low[(lowRow + row) * 4 + index]); };
        const auto hw = [&](int row) { return static_cast<std::int64_t>(high[(highRow + row) * 4 + index]); };
        target.Set(out + index, EvenSample(lw(0), lw(1), lw(2), hw(0), hw(1), hw(2), hw(3)));
        target.Set(out + targetStride + index, OddSample(lw(0), lw(1), lw(2), lw(3), hw(0), hw(1), hw(2), hw(3), hw(4)));
      }
      out += targetStride + targetStride;
      ++lowRow;
      ++highRow;
      if (lowRow + 3 == 20) {
        for (int row = 0; row < 3; ++row) {
          for (int index = 0; index < 4; ++index) low[row * 4 + index] = low[(lowRow + 1 + row) * 4 + index];
        }
        for (int row = 0; row < 4; ++row) {
          for (int index = 0; index < 4; ++index) high[row * 4 + index] = high[(highRow + 1 + row) * 4 + index];
        }
        lowRow = 0;
        highRow = 0;
      }
      loadRow(low, lowRow + 3, l);
      loadRow(high, highRow + 4, h);
      l += step;
      h += step;
    }
    column += 4;
  }
  const std::int32_t remaining = width & 3;
  for (std::int32_t extra = 0; extra < remaining; ++extra) {
    std::int64_t step = step0;
    std::int64_t out = targetStart + column;
    std::int64_t l = lowStart + column;
    std::int64_t h = highStart + column;
    const std::int64_t lowEnd = end + column;
    std::array<std::int32_t, 4> lw{};
    std::array<std::int32_t, 5> hw{};
    if (first != 0) {
      for (int row = 0; row < 4; ++row, l += step) lw[row] = source.Get(l);
      for (int row = 0; row < 5; ++row, h += step) hw[row] = source.Get(h);
    } else {
      lw[1] = source.Get(l);
      l += step;
      lw[0] = lw[2] = source.Get(l);
      l += step;
      lw[3] = source.Get(l);
      l += step;
      hw[1] = hw[2] = source.Get(h);
      h += step;
      hw[0] = hw[3] = source.Get(h);
      h += step;
      hw[4] = source.Get(h);
      h += step;
    }
    for (std::int32_t pair = 0; pair < pairs; ++pair) {
      if (l == lowEnd) {
        l -= step;
        h -= step + step;
        step = -step;
      }
      target.Set(out, EvenSample(lw[0], lw[1], lw[2], hw[0], hw[1], hw[2], hw[3]));
      target.Set(out + targetStride, OddSample(lw[0], lw[1], lw[2], lw[3], hw[0], hw[1], hw[2], hw[3], hw[4]));
      out += targetStride + targetStride;
      lw[0] = lw[1];
      lw[1] = lw[2];
      lw[2] = lw[3];
      lw[3] = source.Get(l);
      hw[0] = hw[1];
      hw[1] = hw[2];
      hw[2] = hw[3];
      hw[3] = hw[4];
      hw[4] = source.Get(h);
      l += step;
      h += step;
    }
    column += 1;
  }
}

// Vertical synthesis, short filter (band height < 16).
void VerticalShort(Plane& target, std::int64_t targetStride, const Plane& source, std::int64_t sourceStride, std::int32_t width,
                   std::int32_t, std::int32_t first, std::int32_t count) {
  const std::int32_t pairs = count >> 1;
  const std::int64_t targetStart = first * targetStride;
  std::int64_t lowStart = 0;
  std::int64_t highStart = sourceStride;
  const std::int64_t step = sourceStride * 2;
  if (first != 0) {
    lowStart += (first / 2) * step;
    highStart += (first / 2) * step;
  }
  for (std::int32_t column = 0; column < width; ++column) {
    std::int64_t out = targetStart + column;
    std::int64_t l = lowStart + column;
    std::int64_t h = highStart + column;
    for (std::int32_t pair = 0; pair < pairs; ++pair) {
      const std::int32_t a = source.Get(l);
      const std::int32_t b = source.Get(h);
      target.Set(out, HalveRounded(ToInt32(static_cast<std::int64_t>(a) * 2 + b)));
      target.Set(out + targetStride, HalveRounded(ToInt32(static_cast<std::int64_t>(a) * 2 - b)));
      out += targetStride + targetStride;
      l += step;
      h += step;
    }
  }
}

// One level of inverse transform, horizontal and vertical passes
// interleaved in strips through `scratch`.
void InverseLevel(Plane& plane, std::int64_t stride, std::int32_t width, std::int32_t height, const std::vector<std::uint8_t>* flags,
                  Plane& scratch) {
  const auto horizontal = width >= 16 ? HorizontalLong : HorizontalShort;
  const auto vertical = height >= 16 ? VerticalLong : VerticalShort;
  std::int32_t horizontalDone = height <= 16 ? height : 12;
  std::int32_t horizontalLeft = height - horizontalDone;
  std::int32_t verticalAt = 0;
  std::int32_t verticalLeft = height;
  horizontal(scratch, stride, plane, stride, width, flags, 0, horizontalDone);
  do {
    std::int32_t rows = verticalLeft <= 12 ? verticalLeft : 8;
    vertical(plane, stride, scratch, stride, width, height, verticalAt, rows);
    verticalAt += rows;
    verticalLeft -= rows;
    if (horizontalLeft != 0) {
      rows = horizontalLeft <= 12 ? horizontalLeft : 8;
      horizontal(scratch, stride, plane, stride, width, flags, horizontalDone, rows);
      horizontalDone += rows;
      horizontalLeft -= rows;
    }
  } while (verticalLeft > 0);
}

}  // namespace

bool DecodeWaveletTexture(std::span<const std::uint8_t> data, std::uint32_t width, std::uint32_t height, bool alpha,
                          std::vector<std::uint8_t>& rgba, std::string& error) {
  const std::uint64_t pixels = static_cast<std::uint64_t>(width) * height;
  // Tiny images are stored uncompressed (RGBA).
  if (pixels <= 256) {
    if (data.size() < pixels * 4) {
      error = "small texture shorter than its pixels";
      return false;
    }
    rgba.assign(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(pixels * 4));
    return true;
  }
  if (width < 16 || height < 16 || (width & 15) != 0 || (height & 15) != 0) {
    error = "texture size not a multiple of 16";
    return false;
  }
  if (pixels > 4096ull * 4096 || pixels > data.size() * 4096ull) {
    error = "texture too large";
    return false;
  }
  const auto w = static_cast<std::int32_t>(width);
  const auto h = static_cast<std::int32_t>(height);
  try {
    const int planeCount = alpha ? 4 : 3;
    std::vector<Plane> planes;
    planes.reserve(4);
    for (int index = 0; index < 4; ++index) {
      planes.emplace_back(static_cast<std::size_t>(pixels));
    }
    std::vector<std::uint8_t> rowFlags(height, 0);
    Plane scratch(static_cast<std::size_t>(pixels));
    std::size_t offset = 4;
    for (int index = 0; index < planeCount; ++index) {
      offset += DecodePlane(data, offset, planes[index], w, h, index == 0 ? &rowFlags : nullptr);
      InverseLevel(planes[index], static_cast<std::int64_t>(w) * 8, w >> 3, h >> 3, nullptr, scratch);
      InverseLevel(planes[index], static_cast<std::int64_t>(w) * 4, w >> 2, h >> 2, nullptr, scratch);
      InverseLevel(planes[index], static_cast<std::int64_t>(w) * 2, w >> 1, h >> 1, nullptr, scratch);
      InverseLevel(planes[index], w, w, h, index == 0 ? &rowFlags : nullptr, scratch);
    }
    if (!alpha) {
      std::fill(planes[3].Samples().begin(), planes[3].Samples().end(), static_cast<std::int16_t>(255));
    }
    rgba.assign(static_cast<std::size_t>(pixels) * 4, 0);
    const auto clamp = [](std::int32_t value) { return static_cast<std::uint8_t>(std::clamp(value, 0, 255)); };
    for (std::size_t index = 0; index < pixels; ++index) {
      std::int32_t a = planes[1].Samples()[index];
      std::int32_t luma = planes[0].Samples()[index];
      std::int32_t c = planes[2].Samples()[index];
      const std::int32_t alphaValue = planes[3].Samples()[index];
      luma -= (a + c) / 4;
      a += luma;
      c += luma;
      rgba[index * 4 + 0] = clamp(a);
      rgba[index * 4 + 1] = clamp(luma);
      rgba[index * 4 + 2] = clamp(c);
      rgba[index * 4 + 3] = clamp(alphaValue);
    }
  } catch (const DecodeError& failure) {
    error = std::string("wavelet texture: ") + failure.what();
    return false;
  }
  return true;
}

}  // namespace port::granny
