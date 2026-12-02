// See DataIni.h.
#include "features/DataIni.h"

#include <algorithm>
#include <array>
#include <cctype>

namespace caravan {

namespace {

std::string_view Trim(std::string_view text) {
  const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
  while (!text.empty() && space(text.front())) {
    text.remove_prefix(1);
  }
  while (!text.empty() && space(text.back())) {
    text.remove_suffix(1);
  }
  return text;
}

bool EqualsIgnoreCase(std::string_view a, std::string_view b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
           return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
         });
}

}  // namespace

std::vector<DataIniEntry> ParseDataIni(std::string_view text) {
  std::array<std::string, 10> files;
  bool inData = false;
  while (!text.empty()) {
    const std::size_t end = text.find('\n');
    std::string_view line = Trim(text.substr(0, end));
    text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
    if (line.empty() || line.front() == ';' || line.front() == '#') {
      continue;
    }
    if (line.front() == '[') {
      const std::size_t close = line.find(']');
      inData = close != std::string_view::npos && EqualsIgnoreCase(Trim(line.substr(1, close - 1)), "Data");
      continue;
    }
    const std::size_t equals = line.find('=');
    if (!inData || equals == std::string_view::npos) {
      continue;
    }
    const std::string_view key = Trim(line.substr(0, equals));
    const std::string_view value = Trim(line.substr(equals + 1));
    if (key.size() == 1 && key[0] >= '0' && key[0] <= '9' && !value.empty()) {
      files[static_cast<std::size_t>(key[0] - '0')] = std::string(value);
    }
  }

  std::vector<DataIniEntry> entries;
  for (int key = 9; key >= 0; --key) {
    if (!files[static_cast<std::size_t>(key)].empty()) {
      entries.push_back({key, files[static_cast<std::size_t>(key)]});
    }
  }
  return entries;
}

}  // namespace caravan
