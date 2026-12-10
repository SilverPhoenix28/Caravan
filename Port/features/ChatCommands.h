// Parsing for Caravan's own chat commands of the form "/name", "/name on" and
// "/name off" (CARAVAN_VSYNC's /vsync, CARAVAN_FPS_COUNTER's /fps). They reach
// the capabilities through the SlashCommands hook points
// (features/plugins/PluginHooks.h).
#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>

namespace caravan {

enum class OnOffCommand { None, Toggle, On, Off };

// `text` is the chat line. Words are split at spaces and compared without
// case. Anything else, including a third word or another argument, gives
// None, so the client answers "Invalid command" as before.
inline OnOffCommand ParseOnOffCommand(const char* text, std::string_view name) {
  if (text == nullptr) {
    return OnOffCommand::None;
  }
  std::string_view rest(text);
  const auto next = [&rest]() {
    std::string word;
    const std::size_t start = rest.find_first_not_of(' ');
    if (start == std::string_view::npos) {
      rest = {};
      return word;
    }
    rest.remove_prefix(start);
    const std::size_t end = std::min(rest.find(' '), rest.size());
    for (const char c : rest.substr(0, end)) {
      word += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    rest.remove_prefix(end);
    return word;
  };
  if (next() != name) {
    return OnOffCommand::None;
  }
  const std::string argument = next();
  if (!next().empty()) {
    return OnOffCommand::None;
  }
  if (argument.empty()) {
    return OnOffCommand::Toggle;
  }
  if (argument == "on") {
    return OnOffCommand::On;
  }
  return argument == "off" ? OnOffCommand::Off : OnOffCommand::None;
}

}  // namespace caravan
