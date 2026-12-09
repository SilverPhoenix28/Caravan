// CARAVAN_CHAT_FILTERS, after the ChatFilters plugin of rodecomp-plugins:
// - NoSwearFilter (default on): manner.txt, the swear-word list, is never
//   loaded, so g_forbiddenWords stays empty and censors nothing.
// - NoLookalikeWarning (default off): incoming whispers no longer warn that
//   the sender's name only looks like a friend's or guild member's.
//   CSession::IsDifferentName is the comparison behind both warnings
//   (IsFriendNameDifferent, IsGuildMemberNameDifferent); answering
//   "clearly different" silences them.
#include "features/CaravanHooks.h"

#if defined(CARAVAN_CHAT_FILTERS)
#include <cstring>

#include "CaravanChatFilters.h"
#include "features/BuiltInSettings.h"

namespace {

struct Settings {
  bool noSwearFilter = true;
  bool noLookalikeWarning = false;
};

const Settings& Get() {
  static const Settings settings = [] {
    const auto values = CARAVAN_BUILT_IN_SETTINGS(ChatFilters);
    Settings result;
    result.noSwearFilter = caravan::PluginSettingBool(values, "NoSwearFilter", true);
    result.noLookalikeWarning = caravan::PluginSettingBool(values, "NoLookalikeWarning", false);
    return result;
  }();
  return settings;
}

}  // namespace

bool CaravanSkipForbiddenWords(const char* name) {
  return Get().noSwearFilter && name != nullptr && _stricmp(name, "manner.txt") == 0;
}

bool CaravanNamesAlwaysDifferent() {
  return Get().noLookalikeWarning;
}

#else

bool CaravanSkipForbiddenWords(const char*) {
  return false;
}

bool CaravanNamesAlwaysDifferent() {
  return false;
}

#endif
