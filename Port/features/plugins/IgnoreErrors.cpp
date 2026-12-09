// CARAVAN_IGNORE_ERRORS, after the IgnoreErrors plugin of rodecomp-plugins:
// error message boxes of the chosen kinds are written to the port log only
// (every box already is, compat's MessageBoxA shims) and not shown; the call
// returns the box's default button. One bool setting per kind:
// - Lua (on): LuaScript::Error (caption: the script or function), boxes
//   captioned "Lua error" / "Lua Error" / "CLuaInstance" or with a .lua /
//   .lub path as caption (CLuaInstance), and the "Fail to load
//   HatEffectInfo\..." boxes of CSession::LoadLuaDataFiles. The plugin makes
//   those loads report success instead; the client goes on either way.
// - Palette (on): "CPaletteRes :: Cannot find File : <name>".
// - Quest (on): "Not found Quest Info" boxes, both the MessageBoxA of
//   UIRenewQuestWnd and the in-game confirm boxes of the quest windows
//   (UIWindowMgr::Confirm, whose hook drops them and answers 0, as the
//   plugin's detour).
// - Resource (on): every other box captioned "Error": ShowErrorDialog and the
//   boxes that copy it. The plugin replaces only the two exported
//   ShowErrorDialog overloads and so still shows the inlined ones.
// - EntryQueue (off): the "Load Failed" boxes about Data\Table\EntryQueue
//   (WARP IgnoreEntryQueueErr).
// The filter is installed at startup (platform/MessageBoxFilter.h).
#include "features/CaravanHooks.h"
#include "features/plugins/PluginHooks.h"

#if defined(CARAVAN_IGNORE_ERRORS)
#include <cstring>
#include <string_view>

#include "CaravanIgnoreErrors.h"
#include "features/BuiltInSettings.h"
#include "platform/Log.h"
#include "platform/MessageBoxFilter.h"

namespace {

struct Settings {
  bool lua = true;
  bool palette = true;
  bool quest = true;
  bool resource = true;
  bool entryQueue = false;
};

const Settings& Get() {
  static const Settings settings = [] {
    const auto values = CARAVAN_BUILT_IN_SETTINGS(IgnoreErrors);
    Settings result;
    result.lua = caravan::PluginSettingBool(values, "Lua", true);
    result.palette = caravan::PluginSettingBool(values, "Palette", true);
    result.quest = caravan::PluginSettingBool(values, "Quest", true);
    result.resource = caravan::PluginSettingBool(values, "Resource", true);
    result.entryQueue = caravan::PluginSettingBool(values, "EntryQueue", false);
    return result;
  }();
  return settings;
}

// LuaScript::Error is running on this thread (CaravanLuaErrorScope).
thread_local int g_luaErrors = 0;

bool StartsWith(std::string_view text, std::string_view prefix) {
  return text.substr(0, prefix.size()) == prefix;
}

bool EndsWithNoCase(std::string_view text, std::string_view suffix) {
  return text.size() >= suffix.size() &&
         _strnicmp(text.data() + text.size() - suffix.size(), suffix.data(), suffix.size()) == 0;
}

bool IsQuestNotFound(std::string_view text) {
  constexpr std::string_view kPrefix = "not found quest info";
  return text.size() >= kPrefix.size() && _strnicmp(text.data(), kPrefix.data(), kPrefix.size()) == 0;
}

enum class Kind { Other, Lua, Palette, Quest, Resource, EntryQueue };

Kind Classify(std::string_view text, std::string_view caption) {
  if (g_luaErrors > 0 || caption == "Lua error" || caption == "Lua Error" || caption == "CLuaInstance" ||
      EndsWithNoCase(caption, ".lua") || EndsWithNoCase(caption, ".lub") ||
      StartsWith(text, "Fail to load HatEffectInfo\\")) {
    return Kind::Lua;
  }
  if (StartsWith(text, "CPaletteRes :: Cannot find File : ")) {
    return Kind::Palette;
  }
  if (IsQuestNotFound(text)) {
    return Kind::Quest;
  }
  if (caption == "Load Failed" && text.find("EntryQueue") != std::string_view::npos) {
    return Kind::EntryQueue;
  }
  if (caption == "Error") {
    return Kind::Resource;
  }
  return Kind::Other;
}

bool Filter(const char* text, const char* caption) {
  const Settings& settings = Get();
  switch (Classify(text != nullptr ? text : "", caption != nullptr ? caption : "")) {
  case Kind::Lua:
    return settings.lua;
  case Kind::Palette:
    return settings.palette;
  case Kind::Quest:
    return settings.quest;
  case Kind::Resource:
    return settings.resource;
  case Kind::EntryQueue:
    return settings.entryQueue;
  case Kind::Other:
    break;
  }
  return false;
}

}  // namespace

void caravan::IgnoreErrorsStarting() {
  const Settings& settings = Get();
  PORT_LOG_INFO("IgnoreErrors: Lua %s, palette %s, quest %s, resource %s, entry queue %s",
                settings.lua ? "on" : "off", settings.palette ? "on" : "off", settings.quest ? "on" : "off",
                settings.resource ? "on" : "off", settings.entryQueue ? "on" : "off");
  port::SetMessageBoxFilter(&Filter);
}

CaravanLuaErrorScope::CaravanLuaErrorScope() {
  ++g_luaErrors;
}

CaravanLuaErrorScope::~CaravanLuaErrorScope() {
  --g_luaErrors;
}

bool CaravanSuppressConfirm(const char* text) {
  if (text == nullptr || !Get().quest || !IsQuestNotFound(text)) {
    return false;
  }
  PORT_LOG_WARN("IgnoreErrors: confirm box not shown: %s", text);
  return true;
}

#else

void caravan::IgnoreErrorsStarting() {}

CaravanLuaErrorScope::CaravanLuaErrorScope() = default;

CaravanLuaErrorScope::~CaravanLuaErrorScope() = default;

bool CaravanSuppressConfirm(const char*) {
  return false;
}

#endif
