// CARAVAN_CHARACTER_DELETION, after the CharacterDeletion plugin of
// rodecomp-plugins:
// - UseEmail (default off): deleting a character asks for the account e-mail
//   and sends it (CH_DELETE_CHAR2), as on the American, German and Brazilian
//   services. CLoginMode::OnChangeState's LOGIN_STATE_REQUEST_DELETE_CHARACTER
//   case picks the packet by g_serviceType, and UIEmailAddressWnd::Paint
//   labels the prompt "birth date" on Korea; both run inside a
//   CaravanDeletionServiceScope, which sets g_serviceType to ServiceAmerica
//   when it is none of those three, as the plugin does around both.
// - Countdown (default off): a character waiting for deletion shows the time
//   left (hours:minutes:seconds, hours may pass 24) instead of the date and
//   time it becomes deletable; the date line is not drawn (WARP moves it out
//   of the button).
#include "features/CaravanHooks.h"

#if defined(CARAVAN_CHARACTER_DELETION)
#include <ctime>

#include "CaravanCharacterDeletion.h"
#include "Contents/Configuration/ServiceConfiguration.h"
#include "Contents/Configuration/ServiceEnums.h"
#include "features/BuiltInSettings.h"

namespace {

struct Settings {
  bool useEmail = false;
  bool countdown = false;
};

const Settings& Get() {
  static const Settings settings = [] {
    const auto values = CARAVAN_BUILT_IN_SETTINGS(CharacterDeletion);
    Settings result;
    result.useEmail = caravan::PluginSettingBool(values, "UseEmail", false);
    result.countdown = caravan::PluginSettingBool(values, "Countdown", false);
    return result;
  }();
  return settings;
}

bool UsesEmail(int type) {
  return type == ServiceAmerica || type == ServiceGermany || type == ServiceBrazil;
}

}  // namespace

CaravanDeletionServiceScope::CaravanDeletionServiceScope() : saved(g_serviceType) {
  if (Get().useEmail && !UsesEmail(saved)) {
    g_serviceType = ServiceAmerica;
  }
}

CaravanDeletionServiceScope::~CaravanDeletionServiceScope() {
  g_serviceType = saved;
}

bool CaravanDeletionCountdown(std::int32_t deleteDate, unsigned short* hour, unsigned short* minute,
                              unsigned short* second) {
  if (!Get().countdown) {
    return false;
  }
  // The client's own clock (Timestamp::IsBeforeNow) is time(), the server's
  // date is a Unix time; past it the countdown stays at 0:00:00 (and the
  // client draws it red).
  const long long left = static_cast<long long>(deleteDate) - static_cast<long long>(std::time(nullptr));
  *hour = *minute = *second = 0;
  if (left > 0) {
    *hour = static_cast<unsigned short>(left / 3600);
    *minute = static_cast<unsigned short>(left / 60 % 60);
    *second = static_cast<unsigned short>(left % 60);
  }
  return true;
}

#else

CaravanDeletionServiceScope::CaravanDeletionServiceScope() : saved(0) {}

CaravanDeletionServiceScope::~CaravanDeletionServiceScope() = default;

bool CaravanDeletionCountdown(std::int32_t, unsigned short*, unsigned short*, unsigned short*) {
  return false;
}

#endif
