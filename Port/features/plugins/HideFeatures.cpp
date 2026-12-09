// CARAVAN_HIDE_FEATURES, after the HideFeatures plugin of rodecomp-plugins:
// - CashShop (default on): no Cash Shop window, no Cash Shop call button, and
//   its hotkey does nothing (it would otherwise ask the server for the shop).
// - Roulette (default on): neither the Roulette window nor its open button.
// - GravityImages (default on): the login screen's Gravity logo, age rating
//   and advertisement images (and the Korean hourly banner, the same
//   T_GameGrade.tga) load as an empty texture.
// - ShowRoulette (default off, needs Roulette off): this client never creates
//   the Roulette's open button; it is created after each map load, and the
//   client's own EnsureWindow case shows it when the "show roulette button"
//   option is on (WARP ShowRoulette).
//
// UIWindowMgr::EnsureWindow creates every window; for a suppressed one it
// returns no window. Unlike the plugin, which creates the Cash Shop call
// button and hides it, Caravan does not create it: its only creator
// (CGameMode::InitializeState) ignores the result, and the manager's other
// uses check its pointer. Gravity images: TextureCache::Load gets the folder
// name "유저인터페이스\" instead, which no file has, so it caches an empty
// texture under that name, as the plugin (rodecomp patch 0009) does;
// returning no texture would crash DrawLoginOverlay.
#include "features/CaravanHooks.h"

#include "Client/Mode/CGameMode.h"

#if defined(CARAVAN_HIDE_FEATURES)
#include <cstring>

#include "CaravanHideFeatures.h"
#include "UI/Window/UIWindowMgr.h"
#include "UI/Window/WindowId.h"
#include "features/BuiltInSettings.h"

namespace {

struct Settings {
  bool cashShop = true;
  bool roulette = true;
  bool gravityImages = true;
  bool showRoulette = false;
};

const Settings& Get() {
  static const Settings settings = [] {
    const auto values = CARAVAN_BUILT_IN_SETTINGS(HideFeatures);
    Settings result;
    result.cashShop = caravan::PluginSettingBool(values, "CashShop", true);
    result.roulette = caravan::PluginSettingBool(values, "Roulette", true);
    result.gravityImages = caravan::PluginSettingBool(values, "GravityImages", true);
    result.showRoulette = !result.roulette && caravan::PluginSettingBool(values, "ShowRoulette", false);
    return result;
  }();
  return settings;
}

// CP949, as the client's texture names: "유저인터페이스\T_", and the same
// without "T_" (the folder, which no file has).
constexpr char kPrefix[] = "\xC0\xAF\xC0\xFA\xC0\xCE\xC5\xCD\xC6\xE4\xC0\xCC\xBD\xBA\\T_";
constexpr char kBlank[] = "\xC0\xAF\xC0\xFA\xC0\xCE\xC5\xCD\xC6\xE4\xC0\xCC\xBD\xBA\\";
constexpr char kAdult[] = "\xC1\xDF\xB7\xC2\xBC\xBA\xC0\xCE.tga";  // 중력성인.tga
constexpr char kTape[] = "\xC5\xD7\xC0\xD4";                        // 테입

// True if `text` is one or more digits followed by `tail`.
bool NumberThen(const char* text, const char* tail) {
  if (*text < '0' || *text > '9') {
    return false;
  }
  while (*text >= '0' && *text <= '9') {
    ++text;
  }
  return std::strcmp(text, tail) == 0;
}

// T_GameGrade.tga, T_R<n>.tga, T_중력성인.tga, T_테입<n>.tga
bool IsGravityImage(const char* name) {
  if (std::strncmp(name, kPrefix, sizeof(kPrefix) - 1) != 0) {
    return false;
  }
  const char* rest = name + sizeof(kPrefix) - 1;
  return std::strcmp(rest, "GameGrade.tga") == 0 || std::strcmp(rest, kAdult) == 0 ||
         (rest[0] == 'R' && NumberThen(rest + 1, ".tga")) ||
         (std::strncmp(rest, kTape, sizeof(kTape) - 1) == 0 && NumberThen(rest + sizeof(kTape) - 1, ".tga"));
}

}  // namespace

bool CaravanSuppressWindow(int id) {
  const Settings& settings = Get();
  return (settings.cashShop && (id == WID_CASHSHOP_WND || id == WID_NCASH_CALLWND)) ||
         (settings.roulette && (id == WID_OPENROULLETTEWND || id == WID_ROULLETTEWND));
}

bool CaravanSwallowCashShopHotkey() {
  return Get().cashShop;
}

const char* CaravanTextureName(const char* name) {
  return name != nullptr && Get().gravityImages && IsGravityImage(name) ? kBlank : name;
}

void CaravanMapLoaded(CGameMode& mode) {
  (void)mode;
  if (Get().showRoulette) {
    g_windowMgr.EnsureWindow(WID_OPENROULLETTEWND);
  }
}

#else

bool CaravanSuppressWindow(int) {
  return false;
}

bool CaravanSwallowCashShopHotkey() {
  return false;
}

const char* CaravanTextureName(const char* name) {
  return name;
}

void CaravanMapLoaded(CGameMode&) {}

#endif
