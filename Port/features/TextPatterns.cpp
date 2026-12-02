// See TextPatterns.h.
#include "features/TextPatterns.h"

#include <cstddef>
#include <utility>

namespace caravan {

namespace {

bool IsDigit(char c) {
  return c >= '0' && c <= '9';
}

// Length of `pattern` matched at text[position], 0 if it does not match; the
// numbers matched by "%d" go to `numbers`.
std::size_t Match(std::string_view text, std::size_t position, std::string_view pattern, std::vector<std::string_view>& numbers) {
  numbers.clear();
  std::size_t t = position;
  for (std::size_t p = 0; p < pattern.size();) {
    if (pattern[p] == '%' && p + 1 < pattern.size() && pattern[p + 1] == 'd') {
      const std::size_t start = t;
      while (t < text.size() && IsDigit(text[t])) {
        ++t;
      }
      if (t == start) {
        return 0;
      }
      numbers.push_back(text.substr(start, t - start));
      p += 2;
    } else if (t < text.size() && text[t] == pattern[p]) {
      ++t;
      ++p;
    } else {
      return 0;
    }
  }
  return t - position;
}

void AppendReplacement(std::string& out, std::string_view replace, const std::vector<std::string_view>& numbers) {
  std::size_t next = 0;
  for (std::size_t r = 0; r < replace.size(); ++r) {
    if (replace[r] == '%' && r + 1 < replace.size() && replace[r + 1] == 'd') {
      if (next < numbers.size()) {
        out += numbers[next++];
      }
      ++r;
    } else {
      out += replace[r];
    }
  }
}

}  // namespace

bool RewriteText(std::string_view text, const std::vector<TextPattern>& patterns, std::string& out) {
  bool korean = false;
  for (const char c : text) {
    if (static_cast<unsigned char>(c) >= 0x80) {
      korean = true;
      break;
    }
  }
  if (!korean) {
    return false;
  }

  std::string result;
  std::vector<std::string_view> numbers;
  bool changed = false;
  for (std::size_t position = 0; position < text.size();) {
    std::size_t length = 0;
    for (const TextPattern& pattern : patterns) {
      const bool startsWithNumber = pattern.find.size() >= 2 && pattern.find[0] == '%' && pattern.find[1] == 'd';
      if (startsWithNumber && position > 0 && IsDigit(text[position - 1])) {
        continue;
      }
      length = Match(text, position, pattern.find, numbers);
      if (length != 0) {
        AppendReplacement(result, pattern.replace, numbers);
        break;
      }
    }
    if (length != 0) {
      position += length;
      changed = true;
      continue;
    }
    const bool lead = static_cast<unsigned char>(text[position]) >= 0x81 && position + 1 < text.size();
    const std::size_t width = lead ? 2 : 1;
    result.append(text.substr(position, width));
    position += width;
  }
  if (changed) {
    out = std::move(result);
  }
  return changed;
}

}  // namespace caravan
