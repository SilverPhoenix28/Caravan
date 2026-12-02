// See PluginSettings.h.
#include "features/PluginSettings.h"

#include <cstddef>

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
// and the usual one-letter escapes). False when it is not a string.
bool ParseString(std::string_view text, std::string& out) {
  out.clear();
  if (text.empty() || (text[0] != '\'' && text[0] != '"')) {
    return false;
  }
  const char quote = text[0];
  for (std::size_t i = 1; i < text.size(); ++i) {
    const char c = text[i];
    if (c == quote) {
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
    setting.isString = ParseString(raw, setting.value);
    if (!setting.isString) {
      setting.value = BareValue(raw);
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

}  // namespace caravan
