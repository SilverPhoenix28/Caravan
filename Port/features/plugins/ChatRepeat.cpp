// CARAVAN_CHAT_REPEAT, after the ChatRepeat plugin of rodecomp-plugins: how
// often the same chat line may be sent in a row before the client refuses it.
//
// CGameMode::ShowRestrictedNotice(grade) is the one check every chat path
// (public, party, guild, whisper, ...) runs with its repeat count, and
// refuses the line when grade >= 2. Mode (Default, Unlimited, Custom) and
// Limit (0-127, the game's 2) decide the grade it sees: below the limit 0
// (allowed); at or over it at least 2, so the game's own exceptions (service
// mode 3, Germany) and its notice stay.
#include "features/CaravanHooks.h"

#if defined(CARAVAN_CHAT_REPEAT)
#include <string>

#include "CaravanChatRepeat.h"
#include "features/BuiltInSettings.h"
#include "platform/Log.h"

namespace {

struct Settings {
  bool unlimited = false;
  int limit = 2;
};

const Settings& Get() {
  static const Settings settings = [] {
    const auto values = CARAVAN_BUILT_IN_SETTINGS(ChatRepeat);
    Settings result;
    const std::string mode = caravan::PluginSettingString(values, "Mode", "Default");
    if (mode == "Unlimited") {
      result.unlimited = true;
    } else if (mode == "Custom") {
      result.limit = static_cast<int>(caravan::PluginSettingInt(values, "Limit", 2, 0, 127));
    } else if (mode != "Default") {
      PORT_LOG_WARN("ChatRepeat: Mode \"%s\" is not Default, Unlimited or Custom; the game's limit stays", mode.c_str());
    }
    PORT_LOG_INFO("ChatRepeat: %s", result.unlimited ? "no limit" : ("limit " + std::to_string(result.limit)).c_str());
    return result;
  }();
  return settings;
}

}  // namespace

int CaravanChatRepeatGrade(int grade) {
  const Settings& settings = Get();
  if (settings.unlimited || grade < settings.limit) {
    return 0;
  }
  return grade < 2 ? 2 : grade;
}

#else

int CaravanChatRepeatGrade(int grade) {
  return grade;
}

#endif
