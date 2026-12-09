// CARAVAN_INPUT_LIMITS, after the InputLimits plugin of rodecomp-plugins
// (all settings default on):
// - Username / Password: the login window accepts an account ID shorter than
//   4 characters / a password shorter than 6 (UILoginWnd's ID_LOGIN test).
// - CharacterName: character creation and rename accept names of 1 to 3
//   characters; an empty name is still refused.
// - GuildNameSpaces: creating a guild accepts a name with spaces (the
//   strchr(name, ' ') test of CGameMode::SendMsg(MM_REQ_MAKE_GUILD); the
//   full-width-space edge test stays).
// - NonAsciiNames: on langtype 1, CSession::ValidateCharacterName accepts
//   bytes 0x80 and up (character names, chat room and shop titles). It shares
//   the hook of CARAVAN_TEXT_CODE_PAGE (Features.cpp, CaravanAllowNonAsciiText).
// The plugin raises the lengths the checks read (UIEditCtrl::Length while
// those handlers run); Caravan's hooks are the length tests themselves.
#include "features/CaravanHooks.h"
#include "features/plugins/PluginHooks.h"

#if defined(CARAVAN_INPUT_LIMITS)
#include "CaravanInputLimits.h"
#include "features/BuiltInSettings.h"

namespace {

struct Settings {
  bool username = true;
  bool password = true;
  bool characterName = true;
  bool guildNameSpaces = true;
  bool nonAsciiNames = true;
};

const Settings& Get() {
  static const Settings settings = [] {
    const auto values = CARAVAN_BUILT_IN_SETTINGS(InputLimits);
    Settings result;
    result.username = caravan::PluginSettingBool(values, "Username", true);
    result.password = caravan::PluginSettingBool(values, "Password", true);
    result.characterName = caravan::PluginSettingBool(values, "CharacterName", true);
    result.guildNameSpaces = caravan::PluginSettingBool(values, "GuildNameSpaces", true);
    result.nonAsciiNames = caravan::PluginSettingBool(values, "NonAsciiNames", true);
    return result;
  }();
  return settings;
}

}  // namespace

bool CaravanLoginLengthsOk(int idLength, int passwordLength) {
  const Settings& settings = Get();
  return (settings.password || passwordLength >= 6) && (settings.username || idLength >= 4);
}

bool CaravanNameTooShort(int length) {
  return Get().characterName ? length < 1 : length < 4;
}

bool CaravanAllowGuildNameSpaces() {
  return Get().guildNameSpaces;
}

bool caravan::InputLimitsAllowNonAsciiNames() {
  return Get().nonAsciiNames;
}

#else

bool CaravanLoginLengthsOk(int idLength, int passwordLength) {
  return passwordLength >= 6 && idLength >= 4;
}

bool CaravanNameTooShort(int length) {
  return length < 4;
}

bool CaravanAllowGuildNameSpaces() {
  return false;
}

bool caravan::InputLimitsAllowNonAsciiNames() {
  return false;
}

#endif
