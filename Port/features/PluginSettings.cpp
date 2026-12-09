// See PluginSettings.h.
#include "features/PluginSettings.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>

namespace caravan {

namespace {

std::string_view Trim(std::string_view text) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
    text.remove_prefix(1);
  }
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r')) {
    text.remove_suffix(1);
  }
  return text;
}

// A TOML string at the start of `text`: '...' (literal) or "..." (with \\, \"
// and the usual one-letter escapes). False when it is not a string. `length`,
// when given, receives the bytes it took, quotes included.
bool ParseString(std::string_view text, std::string& out, std::size_t* length = nullptr) {
  out.clear();
  if (text.empty() || (text[0] != '\'' && text[0] != '"')) {
    return false;
  }
  const char quote = text[0];
  for (std::size_t i = 1; i < text.size(); ++i) {
    const char c = text[i];
    if (c == quote) {
      if (length != nullptr) {
        *length = i + 1;
      }
      return true;
    }
    if (quote == '"' && c == '\\' && i + 1 < text.size()) {
      const char escaped = text[++i];
      switch (escaped) {
        case 'n': out += '\n'; break;
        case 't': out += '\t'; break;
        case 'r': out += '\r'; break;
        default: out += escaped; break;
      }
      continue;
    }
    out += c;
  }
  return false;
}

// A bare value: up to a comment or the end of the line.
std::string BareValue(std::string_view text) {
  const std::size_t comment = text.find('#');
  return std::string(Trim(text.substr(0, comment)));
}

// An array of strings at the start of `text` ('['), which may run over
// several lines with comments between its elements, as the plugin manager and
// people write `list` settings. Returns the bytes it took (up to and with the
// ']'), 0 when it is not a well-formed array of strings.
std::size_t ParseStringArray(std::string_view text, std::vector<std::string>& items) {
  items.clear();
  bool expectItem = true;  // after '[' or ',': a string or the closing ']'
  for (std::size_t i = 1; i < text.size();) {
    const char c = text[i];
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      ++i;
    } else if (c == '#') {
      const std::size_t end = text.find('\n', i);
      i = end == std::string_view::npos ? text.size() : end;
    } else if (c == ']') {
      return i + 1;
    } else if (c == ',' && !expectItem) {
      expectItem = true;
      ++i;
    } else if (expectItem && (c == '\'' || c == '"')) {
      std::string item;
      std::size_t length = 0;
      if (!ParseString(text.substr(i), item, &length)) {
        return 0;
      }
      items.push_back(std::move(item));
      expectItem = false;
      i += length;
    } else {
      return 0;
    }
  }
  return 0;
}

}  // namespace

std::vector<PluginSetting> ParsePluginSettings(std::string_view text) {
  std::vector<PluginSetting> result;
  std::string section;
  bool fromValue = false;  // the current section's entry holds its `value`
  while (!text.empty()) {
    const std::size_t end = text.find('\n');
    const std::string_view line = Trim(text.substr(0, end));
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    if (line.empty() || line[0] == '#') {
      continue;
    }
    if (line[0] == '[') {
      const std::size_t close = line.find(']');
      const std::string_view name = Trim(line.substr(1, close == std::string_view::npos ? std::string_view::npos : close - 1));
      constexpr std::string_view kPrefix = "settings.";
      section = name.substr(0, kPrefix.size()) == kPrefix ? std::string(name.substr(kPrefix.size())) : std::string();
      fromValue = false;
      continue;
    }
    const std::size_t equals = line.find('=');
    if (section.empty() || equals == std::string_view::npos) {
      continue;
    }
    const std::string_view key = Trim(line.substr(0, equals));
    if (key != "value" && key != "default") {
      continue;
    }
    if (key == "default" && fromValue) {
      continue;
    }
    PluginSetting setting{section, {}, false};
    const std::string_view raw = Trim(line.substr(equals + 1));
    if (!raw.empty() && raw[0] == '[') {
      // The array may continue on the next lines: parse from here to the end
      // of the text, then resume after the line holding its ']'.
      const char* const textEnd = text.data() + text.size();
      const std::string_view rest(raw.data(), static_cast<std::size_t>(textEnd - raw.data()));
      const std::size_t length = ParseStringArray(rest, setting.items);
      if (length == 0) {
        continue;  // not an array of strings: ignored like any unknown value
      }
      setting.isList = true;
      const char* const after = raw.data() + length;
      if (after > text.data()) {
        const std::string_view tail(after, static_cast<std::size_t>(textEnd - after));
        const std::size_t newline = tail.find('\n');
        text = tail.substr(newline == std::string_view::npos ? tail.size() : newline + 1);
      }
    } else {
      setting.isString = ParseString(raw, setting.value);
      if (!setting.isString) {
        setting.value = BareValue(raw);
      }
    }
    if (!result.empty() && result.back().name == section) {
      result.back() = std::move(setting);
    } else {
      result.push_back(std::move(setting));
    }
    fromValue = fromValue || key == "value";
  }
  return result;
}

bool PluginSettingBool(const std::vector<PluginSetting>& settings, std::string_view name, bool fallback) {
  for (const PluginSetting& setting : settings) {
    if (setting.name == name && !setting.isString) {
      if (setting.value == "true") {
        return true;
      }
      if (setting.value == "false") {
        return false;
      }
    }
  }
  return fallback;
}

std::vector<std::string> PluginSettingList(const std::vector<PluginSetting>& settings, std::string_view name) {
  for (const PluginSetting& setting : settings) {
    if (setting.name == name && setting.isList) {
      return setting.items;
    }
  }
  return {};
}

namespace {

const PluginSetting* FindBare(const std::vector<PluginSetting>& settings, std::string_view name) {
  for (const PluginSetting& setting : settings) {
    if (setting.name == name && !setting.isString && !setting.isList && !setting.value.empty()) {
      return &setting;
    }
  }
  return nullptr;
}

}  // namespace

long PluginSettingInt(const std::vector<PluginSetting>& settings, std::string_view name, long fallback, long min,
                      long max) {
  const PluginSetting* setting = FindBare(settings, name);
  if (setting == nullptr) {
    return fallback;
  }
  char* end = nullptr;
  const long value = std::strtol(setting->value.c_str(), &end, 10);
  if (end == setting->value.c_str() || *end != '\0') {
    return fallback;
  }
  return std::clamp(value, min, max);
}

double PluginSettingFloat(const std::vector<PluginSetting>& settings, std::string_view name, double fallback,
                          double min, double max) {
  const PluginSetting* setting = FindBare(settings, name);
  if (setting == nullptr) {
    return fallback;
  }
  // By hand rather than strtod: strtod follows the C locale, and a locale
  // with a decimal comma (pt_BR, de_DE) would misread "-45.5".
  const std::string& text = setting->value;
  std::size_t i = 0;
  const bool negative = i < text.size() && (text[i] == '-' || text[i] == '+') && text[i++] == '-';
  double value = 0.0;
  bool digits = false;
  for (; i < text.size() && text[i] >= '0' && text[i] <= '9'; ++i, digits = true) {
    value = value * 10.0 + (text[i] - '0');
  }
  if (i < text.size() && text[i] == '.') {
    double scale = 0.1;
    for (++i; i < text.size() && text[i] >= '0' && text[i] <= '9'; ++i, digits = true, scale /= 10.0) {
      value += (text[i] - '0') * scale;
    }
  }
  if (!digits || i != text.size()) {
    return fallback;
  }
  return std::clamp(negative ? -value : value, min, max);
}

std::string PluginSettingString(const std::vector<PluginSetting>& settings, std::string_view name,
                                std::string_view fallback) {
  for (const PluginSetting& setting : settings) {
    if (setting.name == name && setting.isString) {
      return setting.value;
    }
  }
  return std::string(fallback);
}

}  // namespace caravan
