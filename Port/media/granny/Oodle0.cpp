// Oodle0 decompression; see Oodle0.h.
//
// Section layout:
//   bytes 0..35   three block headers, 3 x u32 each (little endian):
//                 [0] low 9 bits: escape range of literal bytes,
//                     high 23 bits: largest match distance;
//                 [1] low 9 bits: literal alphabet size,
//                     high 23 bits: alphabet size of the high distance part;
//                 [2] four bytes, one per group of 16 length contexts
//                     (most significant byte = contexts 0..15): alphabet sizes.
//   bytes 36..    one arithmetic-coded bit stream shared by the three blocks,
//                 read as little-endian 32-bit words, least significant bit
//                 first.
// The output is split into three blocks at the section's first16Bit /
// first8Bit offsets; each block starts with fresh models, the bit stream
// continues. Empty blocks are skipped.
//
// Every model is adaptive with an escape symbol (index 0): when it is coded,
// the new symbol's value follows as a uniform number and joins the model.
// All arithmetic must match the encoder bit for bit, including the 16-bit
// wrap-around of the counters and the rescale order.
#include "media/granny/Oodle0.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <stdexcept>

namespace port::granny {
namespace {

// Thrown inside the decoder, turned into `false` by DecompressOodle0.
struct DecodeError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

std::uint32_t ReverseBits(std::uint32_t value, int count) {
  std::uint32_t result = 0;
  for (int bit = 0; bit < count; ++bit) {
    result = (result << 1) | ((value >> bit) & 1u);
  }
  return result;
}

// Least-significant-bit-first reader over little-endian 32-bit words.
// Reads past the end yield zero bits, like the reference.
class BitReader {
 public:
  BitReader(std::span<const std::uint8_t> data, std::size_t offset) : data_(data), position_(offset) {}

  std::uint32_t Get(int count) {
    if (count == 0) {
      return 0;
    }
    const std::uint32_t mask = (count == 32) ? 0xFFFFFFFFu : ((1u << count) - 1u);
    if (available_ >= count) {
      const std::uint32_t value = bits_ & mask;
      bits_ = (count == 32) ? 0 : (bits_ >> count);
      available_ -= count;
      return value;
    }
    const std::uint32_t word = NextWord();
    const int fromWord = count - available_;  // 1..31
    const std::uint32_t low = word & ((1u << fromWord) - 1u);
    const std::uint32_t value = bits_ | (low << available_);
    bits_ = word >> fromWord;
    available_ = available_ + 32 - count;
    return value;
  }

  std::uint32_t Get1() {
    if (available_ != 0) {
      const std::uint32_t value = bits_ & 1u;
      bits_ >>= 1;
      --available_;
      return value;
    }
    const std::uint32_t word = NextWord();
    bits_ = word >> 1;
    available_ = 31;
    return word & 1u;
  }

 private:
  std::uint32_t NextWord() {
    std::uint32_t word = 0;
    for (int index = 0; index < 4; ++index) {
      if (position_ + index < data_.size()) {
        word |= static_cast<std::uint32_t>(data_[position_ + index]) << (index * 8);
      }
    }
    position_ += 4;
    return word;
  }

  std::span<const std::uint8_t> data_;
  std::size_t position_;
  std::uint32_t bits_ = 0;
  int available_ = 0;
};

// 31-bit arithmetic decoder.
class ArithmeticDecoder {
 public:
  ArithmeticDecoder(std::span<const std::uint8_t> data, std::size_t offset) : bits_(data, offset) {
    code_ = ReverseBits(bits_.Get(31), 31);
  }

  // The cumulative count the current code falls on, for a total of `total`.
  std::uint32_t GetCount(std::uint32_t total) const {
    if (total == 0) {
      return 0;
    }
    const std::int64_t range = static_cast<std::int64_t>(high_) - low_ + 1;
    const std::int64_t value = (static_cast<std::int64_t>(code_) - low_ + 1) * total - 1;
    return static_cast<std::uint32_t>(FloorDivide(value, range));
  }

  // A uniform value in [0, total).
  std::uint32_t GetValue(std::uint32_t total) {
    std::uint32_t value = GetCount(total);
    if (value >= total) {
      value = total - 1;
    }
    Remove(value, 1, total);
    return value;
  }

  // Consumes the interval [start, start + count) out of `total`.
  void Remove(std::uint32_t start, std::uint32_t count, std::uint32_t total) {
    if (total == 0) {
      return;
    }
    std::uint32_t high = high_;
    std::uint32_t low = low_;
    std::uint32_t code = code_;
    const std::uint64_t range = static_cast<std::uint64_t>(high) - low + 1;
    high = low + static_cast<std::uint32_t>(range * (static_cast<std::uint64_t>(start) + count) / total) - 1;
    low = low + static_cast<std::uint32_t>(range * start / total);
    if (((high ^ low) & 0x40000000u) == 0) {
      while (((high ^ low) & 0x7F800000u) == 0) {
        low <<= 8;
        high = (high << 8) | 0xFFu;
        code = (code << 8) | ReverseBits(bits_.Get(8), 8);
      }
      if (((high ^ low) & 0x78000000u) == 0) {
        low <<= 4;
        high = (high << 4) | 0xFu;
        code = (code << 4) | ReverseBits(bits_.Get(4), 4);
      }
      while (((high ^ low) & 0x40000000u) == 0) {
        low <<= 1;
        high = (high << 1) | 1u;
        code = (code << 1) | bits_.Get1();
      }
    }
    while ((low & 0x20000000u) != 0 && (high & 0x20000000u) == 0) {
      code ^= 0x20000000u;
      low = (low & 0x1FFFFFFFu) << 1;
      high = (high << 1) | 0x40000001u;
      code = (code << 1) | bits_.Get1();
    }
    high_ = high & 0x7FFFFFFFu;
    low_ = low & 0x7FFFFFFFu;
    code_ = code & 0x7FFFFFFFu;
  }

 private:
  static std::int64_t FloorDivide(std::int64_t value, std::int64_t divisor) {
    std::int64_t quotient = value / divisor;
    if ((value % divisor != 0) && ((value < 0) != (divisor < 0))) {
      --quotient;
    }
    return quotient;
  }

  BitReader bits_;
  std::uint32_t high_ = 0x7FFFFFFFu;
  std::uint32_t low_ = 0;
  std::uint32_t code_ = 0;
};

// Bin layout of a model: 16 bins of cumulative totals over the symbol
// counts, the last one open-ended. Picks the bin size that balances them.
struct BinLayout {
  std::uint32_t size = 0;
  int shift = 15;
  std::uint32_t lastStart = 0;
};

BinLayout ChooseBins(std::uint32_t symbols) {
  if (symbols < 6) {
    return BinLayout{0, 15, 0};
  }
  std::uint32_t best = 0xFFFFFFFFu;
  int bestShift = 0;
  for (int shift = 0; shift < 16; ++shift) {
    const std::uint32_t binSize = 1u << shift;
    const std::uint32_t bins = std::min<std::uint32_t>((symbols + binSize - 1) / binSize, 16);
    std::int64_t last = static_cast<std::int64_t>(symbols) - static_cast<std::int64_t>(binSize) * (bins - 1);
    if (last < binSize) {
      last = binSize;
    }
    if (last < best) {
      bestShift = shift;
      best = static_cast<std::uint32_t>(last);
    }
    if (binSize > symbols) {
      break;
    }
  }
  const std::uint32_t size = 1u << bestShift;
  return BinLayout{size, bestShift, 15 * size};
}

// Result of decoding a symbol: a known value, or an escape that introduces a
// new symbol at `escapeIndex` whose value follows in the stream.
struct Symbol {
  bool escape = false;
  std::uint32_t escapeIndex = 0;
  std::uint32_t value = 0;
};

class AdaptiveModel {
 public:
  explicit AdaptiveModel(std::uint32_t uniqueValues) : unique_(uniqueValues) {
    if (uniqueValues > (1u << 21)) {
      throw DecodeError("alphabet too large");
    }
    const std::size_t capacity = (uniqueValues + 5) & ~3u;
    counts_.assign(capacity, 0);
    values_.assign(capacity, 0);
    bins_ = ChooseBins(uniqueValues + 1);
    Add(0, 3);
  }

  Symbol Decode(ArithmeticDecoder& decoder) {
    if (totals_[15] >= 0x4000) {
      Rescale();
    }
    const std::uint32_t total = totals_[15];
    const std::uint32_t target = decoder.GetCount(total);
    std::uint32_t cumulative = 0;
    const std::uint32_t index = Find(target, cumulative);
    const std::uint32_t frequency = counts_[index];
    AddToTotals(index, 1);
    // The total before this symbol's increment (Remove ignores a zero total).
    decoder.Remove(cumulative, frequency, totals_[15] > 0 ? totals_[15] - 1u : 0u);
    counts_[index] = static_cast<std::uint16_t>(counts_[index] + 1);
    if (index == 0) {
      ++number_;
      if (number_ >= counts_.size()) {
        throw DecodeError("escape beyond model capacity");
      }
      Add(number_, 2);
      if (number_ == unique_) {
        Subtract(0, counts_[0]);
      }
      return Symbol{true, number_, 0};
    }
    return Symbol{false, 0, values_[index]};
  }

  void SetEscaped(std::uint32_t index, std::uint32_t value) { values_[index] = static_cast<std::uint16_t>(value); }

 private:
  std::uint32_t BinOf(std::uint32_t index) const { return index < bins_.lastStart ? (index >> bins_.shift) : 15; }

  std::uint32_t Find(std::uint32_t target, std::uint32_t& cumulative) const {
    std::uint32_t low = 0;
    std::uint32_t high = 16;
    while (low < high) {
      const std::uint32_t middle = (low + high) >> 1;
      if (target < totals_[middle]) {
        high = middle;
      } else {
        low = middle + 1;
      }
    }
    const std::uint32_t bin = low;
    std::size_t start;
    std::size_t end;
    if (bin < 15) {
      start = static_cast<std::size_t>(bin) << bins_.shift;
      end = std::min(start + (std::size_t{1} << bins_.shift), counts_.size());
    } else {
      start = bins_.lastStart;
      end = counts_.size();
    }
    std::uint32_t sum = bin > 0 && bin <= 16 ? totals_[std::min<std::uint32_t>(bin, 16) - 1] : 0;
    for (std::size_t index = start; index < end; ++index) {
      const std::uint32_t count = counts_[index];
      if (target < sum + count) {
        cumulative = sum;
        return static_cast<std::uint32_t>(index);
      }
      sum += count;
    }
    throw DecodeError("count outside the model total");
  }

  void AddToTotals(std::uint32_t index, std::uint32_t amount) {
    if (index >= bins_.lastStart) {
      totals_[15] = static_cast<std::uint16_t>(totals_[15] + amount);
      return;
    }
    for (std::uint32_t bin = index >> bins_.shift; bin < 16; ++bin) {
      totals_[bin] = static_cast<std::uint16_t>(totals_[bin] + amount);
    }
  }

  void Add(std::uint32_t index, std::uint32_t amount) {
    AddToTotals(index, amount);
    counts_[index] = static_cast<std::uint16_t>(counts_[index] + amount);
  }

  void Subtract(std::uint32_t index, std::uint32_t amount) {
    counts_[index] = static_cast<std::uint16_t>(counts_[index] - amount);
    if (index >= bins_.lastStart) {
      totals_[15] = static_cast<std::uint16_t>(totals_[15] - amount);
      return;
    }
    for (std::uint32_t bin = index >> bins_.shift; bin < 16; ++bin) {
      totals_[bin] = static_cast<std::uint16_t>(totals_[bin] - amount);
    }
  }

  // Halves the counts, drops symbols that fall to one or less (the last
  // symbol takes their slot), moves the most frequent symbol to the start
  // of its bin, and rebuilds the totals.
  void Rescale() {
    bins_ = ChooseBins(number_ + 1);
    std::array<std::uint32_t, 16> binTotals{};
    counts_[0] = static_cast<std::uint16_t>(counts_[0] >> 1);
    binTotals[BinOf(0)] += counts_[0];

    std::uint32_t largest = 0;
    std::uint32_t largestIndex = 0;
    bool done = false;
    for (std::uint32_t index = 1; index <= number_ && !done;) {
      while (counts_[index] <= 1) {
        if (index < number_) {
          counts_[index] = counts_[number_];
          values_[index] = values_[number_];
          counts_[number_] = 0;
          --number_;
        } else {
          counts_[index] = 0;
          --number_;
          done = true;
          break;
        }
      }
      if (done) {
        break;
      }
      counts_[index] = static_cast<std::uint16_t>(counts_[index] >> 1);
      if (counts_[index] > largest) {
        largest = counts_[index];
        largestIndex = index;
      }
      binTotals[BinOf(index)] += counts_[index];
      ++index;
    }

    if (largest != 0) {
      std::uint32_t top = number_ < bins_.lastStart ? ((number_ >> bins_.shift) << bins_.shift) : bins_.lastStart;
      if (top == 0) {
        top = 1;
      }
      if (largestIndex != top) {
        const std::uint32_t displaced = counts_[top];
        counts_[top] = counts_[largestIndex];
        binTotals[BinOf(top)] += counts_[top] - displaced;
        binTotals[BinOf(largestIndex)] += displaced - counts_[top];
        counts_[largestIndex] = static_cast<std::uint16_t>(displaced);
        std::swap(values_[top], values_[largestIndex]);
      }
    }

    if (number_ != unique_ && counts_[0] == 0) {
      counts_[0] = static_cast<std::uint16_t>(counts_[0] + 2);
      binTotals[BinOf(0)] += 2;
    }

    std::uint32_t running = 0;
    for (int bin = 0; bin < 16; ++bin) {
      running += binTotals[bin];
      totals_[bin] = static_cast<std::uint16_t>(running);
    }
  }

  std::uint32_t unique_;
  std::array<std::uint16_t, 16> totals_{};
  std::vector<std::uint16_t> counts_;
  std::vector<std::uint16_t> values_;
  std::uint32_t number_ = 0;
  BinLayout bins_;
};

std::uint32_t DecodeValue(AdaptiveModel& model, ArithmeticDecoder& decoder, std::uint32_t escapeRange) {
  const Symbol symbol = model.Decode(decoder);
  if (symbol.escape) {
    const std::uint32_t value = decoder.GetValue(escapeRange);
    model.SetEscaped(symbol.escapeIndex, value);
    return value;
  }
  return symbol.value;
}

struct BlockHeader {
  std::uint32_t maxOffsetAndByte = 0;
  std::uint32_t uniqueOffsetAndByte = 0;
  std::uint32_t uniqueLengths = 0;

  std::uint32_t ByteEscapeRange() const { return maxOffsetAndByte & 0x1FFu; }
  std::uint32_t MaxOffset() const { return maxOffsetAndByte >> 9; }
  std::uint32_t UniqueBytes() const { return uniqueOffsetAndByte & 0x1FFu; }
  std::uint32_t UniqueOffsets() const { return uniqueOffsetAndByte >> 9; }
  std::uint32_t UniqueLengths(std::uint32_t context) const {
    const std::uint32_t group = std::min<std::uint32_t>(context / 16, 3);
    return (uniqueLengths >> ((3 - group) * 8)) & 0xFFu;
  }
};

constexpr std::uint32_t kLengthContexts = 65;
constexpr std::uint32_t kLongLengths[4] = {128, 192, 256, 512};

// Decodes one block into output[position, end). Returns the new position.
std::size_t DecodeBlock(const BlockHeader& header, ArithmeticDecoder& decoder, std::vector<std::uint8_t>& output, std::size_t position,
                        std::size_t end) {
  const std::uint32_t maxOffset = header.MaxOffset();
  const std::uint32_t lowRange = std::min<std::uint32_t>(maxOffset, 4);
  AdaptiveModel bytes(header.UniqueBytes());
  std::vector<AdaptiveModel> lengths;
  lengths.reserve(kLengthContexts);
  for (std::uint32_t context = 0; context < kLengthContexts; ++context) {
    lengths.emplace_back(header.UniqueLengths(context));
  }
  AdaptiveModel offsetLow(lowRange);
  AdaptiveModel offsetHigh(header.UniqueOffsets());
  std::uint32_t decoded = 0;
  std::uint32_t lastLength = 0;

  while (position < end) {
    const std::uint32_t token = DecodeValue(lengths[lastLength], decoder, kLengthContexts);
    if (token >= kLengthContexts) {
      throw DecodeError("length token out of range");
    }
    lastLength = token;
    if (token == 0) {
      const std::uint32_t value = DecodeValue(bytes, decoder, header.ByteEscapeRange());
      if (value > 255) {
        throw DecodeError("literal out of range");
      }
      output[position++] = static_cast<std::uint8_t>(value);
      ++decoded;
      continue;
    }
    const std::uint32_t length = token >= 61 ? kLongLengths[token - 61] : token + 1;
    const std::uint32_t low = DecodeValue(offsetLow, decoder, lowRange);
    const std::uint32_t highRange = (std::min(maxOffset, decoded) >> 2) + 1;
    const std::uint32_t high = DecodeValue(offsetHigh, decoder, highRange);
    const std::size_t distance = low + 1 + (static_cast<std::size_t>(high) << 2);
    if (distance == 0 || distance > position) {
      throw DecodeError("match distance out of range");
    }
    if (position + length > output.size()) {
      throw DecodeError("match runs past the section");
    }
    const std::size_t from = position - distance;
    for (std::uint32_t index = 0; index < length; ++index) {
      output[position + index] = output[from + index];
    }
    position += length;
    decoded += length;
  }
  return position;
}

}  // namespace

bool DecompressOodle0(const Oodle0Section& section, std::span<const std::uint8_t> input, std::vector<std::uint8_t>& output,
                      std::string& error) {
  output.assign(section.expandedSize, 0);
  if (section.expandedSize == 0) {
    return true;
  }
  if (input.size() < 36) {
    error = "Oodle0 section shorter than its block headers";
    return false;
  }
  if (section.expandedSize > (256u << 20) || section.expandedSize > input.size() * 1024) {
    error = "Oodle0 expanded size out of range";
    return false;
  }
  BlockHeader headers[3];
  for (int block = 0; block < 3; ++block) {
    std::uint32_t words[3];
    for (int word = 0; word < 3; ++word) {
      const std::size_t at = static_cast<std::size_t>(block * 3 + word) * 4;
      words[word] = input[at] | (input[at + 1] << 8) | (input[at + 2] << 16) | (static_cast<std::uint32_t>(input[at + 3]) << 24);
    }
    headers[block] = BlockHeader{words[0], words[1], words[2]};
  }
  const auto clampStop = [&](std::uint32_t value) { return std::min(value, section.expandedSize); };
  std::uint32_t stops[4] = {0, clampStop(section.first16Bit), clampStop(section.first8Bit), section.expandedSize};
  if (stops[2] < stops[1]) {
    stops[2] = stops[1];
  }
  try {
    ArithmeticDecoder decoder(input, 36);
    std::size_t position = 0;
    for (int block = 0; block < 3; ++block) {
      if (stops[block + 1] > stops[block]) {
        position = DecodeBlock(headers[block], decoder, output, position, stops[block + 1]);
      }
    }
    if (position != section.expandedSize) {
      error = "Oodle0 decoded " + std::to_string(position) + " bytes, expected " + std::to_string(section.expandedSize);
      return false;
    }
  } catch (const DecodeError& failure) {
    error = std::string("Oodle0: ") + failure.what();
    return false;
  }
  return true;
}

}  // namespace port::granny
