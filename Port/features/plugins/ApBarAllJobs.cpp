// CARAVAN_AP_BAR_ALL_JOBS, after the ApBarAllJobs plugin of rodecomp-plugins:
// the AP bar of the basic info window and of the player gauge, which the game
// shows for 4th jobs only, is shown for every job (Mode "AllJobs") or for
// none (Mode "Never", NEMO SetAlwaysHidePlayerApBar).
//
// The client decides the layout by asking
// CSession::IsTreeGroupThree(GetDisplayJob()) in nine places: the basic info
// window's constructor, SetHeight, RefreshLayout and Paint, EnsureWindow's
// first size for it, BasicInfoWndInfo::IsValid / Reset (the saved size, 71 /
// 149 with the bar, 55 / 134 without; a mismatch reset the window on every
// login) and the two player gauge messages of CGameMode::SendMsg. The plugin
// forces IsTreeGroupThree's answer while those run (and suspends it in the
// level-cap lookups they call); each of these places here asks
// CaravanApBar(<the real answer>) instead, so nothing else sees a changed job
// class.
#include "features/CaravanHooks.h"

#if defined(CARAVAN_AP_BAR_ALL_JOBS)
#include <string>

#include "CaravanApBarAllJobs.h"
#include "features/BuiltInSettings.h"
#include "platform/Log.h"

namespace {

bool Show() {
  static const bool show = [] {
    const auto values = CARAVAN_BUILT_IN_SETTINGS(ApBarAllJobs);
    const std::string mode = caravan::PluginSettingString(values, "Mode", "AllJobs");
    const bool result = mode != "Never";
    if (mode != "AllJobs" && mode != "Never") {
      PORT_LOG_WARN("ApBarAllJobs: unknown Mode \"%s\", using AllJobs", mode.c_str());
    }
    PORT_LOG_INFO("ApBarAllJobs: AP bar %s", result ? "for every job" : "for no job");
    return result;
  }();
  return show;
}

}  // namespace

bool CaravanApBar(bool fourthJob) {
  (void)fourthJob;
  return Show();
}

#else

bool CaravanApBar(bool fourthJob) {
  return fourthJob;
}

#endif
