// CARAVAN_KOREAN_NOTICES, after the KoreanNotices plugin of rodecomp-plugins:
// - always: the Korean hourly banner (CRenderer::DrawHourlyBanner, the
//   game-grade image that fades in when the hour turns, Korea only) is not
//   drawn.
// - HelpMessage (default off): on Korea, the first map after login prints the
//   help lines (MM_PROCESS_TALK_TYPE TT_EX_HELP) and asks for the remaining
//   play time (MM_BILLING_INFO); off skips both, as WARP NoHelpMsg.
// - PlayTimeNotice (default on): every full hour after login,
//   CGameMode::ProcessIncomingPackets shows "%d hours have passed" in Korean
//   whatever the service; off marks the hour as already announced, as WARP
//   NoHourly's play-time half.
#include "features/CaravanHooks.h"

#if defined(CARAVAN_KOREAN_NOTICES)
#include "CaravanKoreanNotices.h"
#include "features/BuiltInSettings.h"

namespace {

struct Settings {
  bool helpMessage = false;
  bool playTimeNotice = true;
};

const Settings& Get() {
  static const Settings settings = [] {
    const auto values = CARAVAN_BUILT_IN_SETTINGS(KoreanNotices);
    Settings result;
    result.helpMessage = caravan::PluginSettingBool(values, "HelpMessage", false);
    result.playTimeNotice = caravan::PluginSettingBool(values, "PlayTimeNotice", true);
    return result;
  }();
  return settings;
}

}  // namespace

bool CaravanHideHourlyBanner() {
  return true;
}

bool CaravanSkipLoginHelp() {
  return !Get().helpMessage;
}

bool CaravanSkipPlayTimeNotice() {
  return !Get().playTimeNotice;
}

#else

bool CaravanHideHourlyBanner() {
  return false;
}

bool CaravanSkipLoginHelp() {
  return false;
}

bool CaravanSkipPlayTimeNotice() {
  return false;
}

#endif
