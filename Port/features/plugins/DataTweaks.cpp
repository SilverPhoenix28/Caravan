// CARAVAN_DATA_TWEAKS, after the DataTweaks plugin of rodecomp-plugins
// (Plugins/Data/DataTweaks): data limits and how some data is loaded. Each
// setting acts at its own hook point (CaravanHooks.h); at the plugin's
// default a setting changes nothing.
// - EmblemMaxSize (51200): CGuildMgr's m_maxEmblemSize is the largest guild emblem,
//   read by the upload check (UIGuildWnd) and by CEmblemRes::Load, which
//   sizes its decompression buffer at 1.2 times it. Set once g_guildMgr
//   exists.
// - ViewIdLimit (3000): InitResourceNameTables names headgear view ids 1 to
//   2999 from ReqAccName (accname.lub) and fills the table with
//   "_병아리모자" first; the rest of the table is grown and read the same way.
// - No3DBoneLimit (off): GrannyAnimationLibrary::GetAnimation loads 3D
//   monster animations only for ids up to 9 (JT_WIZARD). On, ids 10 to 99
//   (the library's 100 rows) load model\3dmob_bone\<id>_<action>.gr2 for
//   every action, and the "too many vertex granny model!" box is dropped.
// - EffectToolAllMaps (off): LoadMapEffectScript returns before reading Lua
//   Files\EffectTool\<map> on maps without emitter effects; on, it reads it
//   on every map.
// - StateIconsFromLub (off): GetEFSTImgFileName falls back to its built-in
//   icon names when stateiconimginfo's GetEFSTImgFileName gives nothing; on,
//   only the Lua answer counts (null for none, which the caller skips).
// - ItemInfoPerServer (off): the item info file is run when a character
//   server is chosen rather than at launch, its main() given the server
//   name, so one file can describe several servers' items. The file is the
//   client's (System\iteminfo_true.lub, CItemInfoMgr::GetFileName); the
//   plugin opens SystemEN\iteminfo.lua, which is what CARAVAN_CUSTOM_PATHS'
//   default ItemInfo setting redirects the client's name to (luaL_loadfile
//   goes through CaravanCustomPath), so with that capability on they agree.
// - CaptchaBufferSize (39600): the decompression buffer of the two captcha
//   windows' images.
// - HomunAiSkills (off): the AI's SkillGround / SkillObject drop their
//   homunculus / mercenary skill checks (and SkillObject its "skill known"
//   check), so the AI script may ask for any skill; the server still
//   decides. The client's own bodies are copied otherwise, with null checks
//   on the actors they look up.
// - CpsUncompress is not offered: it loads Gravity's cps.dll, a 32-bit
//   Windows DLL that a 64-bit (or Linux / macOS) client cannot load. A file
//   that turns it on gets a warning in the log.
// The plugins repository carries no licence: this is Caravan's own code,
// written from the plugin's description of each setting and the client.
#include "features/CaravanHooks.h"

#if defined(CARAVAN_DATA_TWEAKS)
#include <cstdint>
#include <cstdio>
#include <map>
#include <new>
#include <string>

#include "CaravanDataTweaks.h"
#include "Client/Mode/CGameMode.h"
#include "Client/Mode/ModeMessage.h"
#include "Client/Mode/ModeMgr.h"
#include "Client/Session/Session.h"
#include "Contents/Actors/ActorEnums.h"
#include "Contents/Actors/ActorStateFlags.h"
#include "Contents/Actors/GameActor.h"
#include "Contents/Actors/Pc.h"
#include "Contents/Guild/GuildMgr.h"
#include "Contents/Items/ItemDescription.h"
#include "Contents/Items/ItemInfoMgr.h"
#include "Contents/Skills/SkillInfo.h"
#include "Contents/World/World.h"
#include "File/ResourcePath.h"
#include "Resource/Models/GrannyModelResource.h"
#include "Script/LuaScript.h"
#include "Script/NLuaState.h"
#include "features/BuiltInSettings.h"
#include "platform/Log.h"

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

#include <windows.h>

extern const char* g_animationNames[5];

namespace {

constexpr int kClientEmblemMaxSize = 51200;
constexpr int kClientViewIds = 3000;
constexpr unsigned long kClientCaptchaBuffer = 39600;
constexpr unsigned kFirstBoneJob = 10;     // JT_WIZARD + 1
constexpr unsigned kLibraryJobs = 100;     // GrannyAnimationLibrary::animations' rows
constexpr unsigned kLastAction = 4;        // g_animationNames: stand .. damage
// "_병아리모자" in CP949: the name InitResourceNameTables gives view ids
// ReqAccName does not name.
constexpr const char* kUnknownAccessory = "_\xBA\xB4\xBE\xC6\xB8\xAE\xB8\xF0\xC0\xDA";

struct Settings {
  int emblemMaxSize = kClientEmblemMaxSize;
  int viewIdLimit = kClientViewIds;
  bool no3DBoneLimit = false;
  bool effectToolAllMaps = false;
  bool stateIconsFromLub = false;
  bool itemInfoPerServer = false;
  unsigned long captchaBufferSize = kClientCaptchaBuffer;
  bool homunAiSkills = false;
};

const Settings& Get() {
  static const Settings settings = [] {
    const auto values = CARAVAN_BUILT_IN_SETTINGS(DataTweaks);
    Settings result;
    // The plugin's ranges (its plugin.toml).
    result.emblemMaxSize = static_cast<int>(
        caravan::PluginSettingInt(values, "EmblemMaxSize", kClientEmblemMaxSize, 1, 0x7FFFFFFF));
    result.viewIdLimit =
        static_cast<int>(caravan::PluginSettingInt(values, "ViewIdLimit", kClientViewIds, kClientViewIds, 32000));
    result.no3DBoneLimit = caravan::PluginSettingBool(values, "No3DBoneLimit", false);
    result.effectToolAllMaps = caravan::PluginSettingBool(values, "EffectToolAllMaps", false);
    result.stateIconsFromLub = caravan::PluginSettingBool(values, "StateIconsFromLub", false);
    result.itemInfoPerServer = caravan::PluginSettingBool(values, "ItemInfoPerServer", false);
    result.captchaBufferSize = static_cast<unsigned long>(
        caravan::PluginSettingInt(values, "CaptchaBufferSize", static_cast<long>(kClientCaptchaBuffer), 1, 100000));
    result.homunAiSkills = caravan::PluginSettingBool(values, "HomunAiSkills", false);
    if (caravan::PluginSettingBool(values, "CpsUncompress", false)) {
      PORT_LOG_WARN("DataTweaks: CpsUncompress is not supported (cps.dll is a 32-bit Windows DLL); "
                    "the client's zlib is kept");
    }
    return result;
  }();
  return settings;
}

// What the client's AI functions check before acting: the homunculus or
// mercenary is standing, walking or taking damage.
bool CanAct(const CGameActor* actor) {
  return actor != nullptr &&
         (actor->render.state == ST_MOVE || actor->render.state == ST_STAND || actor->render.state == ST_DAMAGE);
}

bool IsAiActor(std::uint32_t aid) {
  return g_session.IsHomunAid(aid) || g_session.IsMercenaryAid(aid);
}

// CItemInfoMgr::Load, with the server name passed to the file's main().
bool LoadItemInfo(const std::string& server) {
  NLuaState lua;
  if (!lua.IsValid()) {
    return false;
  }
  lua_State* state = lua.GetState();
  luaL_openlibs(state);
  lua_register(state, "AddItem", CItemInfoMgr::LuaAddItem);
  lua_register(state, "AddItemUnidentifiedDesc", CItemInfoMgr::LuaAddItemUnidentifiedDesc);
  lua_register(state, "AddItemIdentifiedDesc", CItemInfoMgr::LuaAddItemIdentifiedDesc);
  lua_register(state, "AddItemEffectInfo", CItemInfoMgr::LuaAddItemEffectInfo);
  lua_register(state, "AddItemIsCostume", CItemInfoMgr::LuaAddItemIsCostume);
  lua_register(state, "AddItemPackageID", CItemInfoMgr::LuaAddItemPackageID);
  // The client's error boxes, so a broken file reads the same either way.
  if (luaL_loadfile(state, CItemInfoMgr::GetFileName()) != 0 || lua_pcall(state, 0, 0, 0) != 0) {
    MessageBoxA(nullptr, lua_tostring(state, -1), "CItemInfoMgr", 0);
    return false;
  }
  lua_getglobal(state, "main");
  lua_pushstring(state, server.c_str());
  if (lua_pcall(state, 1, 2, 0) != 0) {
    MessageBoxA(nullptr, lua_tostring(state, -1), "CItemInfoMgr", 0);
    return false;
  }
  if (!lua_isstring(state, -1)) {
    MessageBoxA(nullptr, "second return value is not string...", "CItemInfoMgr", 0);
    return false;
  }
  if (!lua_toboolean(state, -2)) {
    const std::string message = std::string("error found :") + lua_tostring(state, -1);
    MessageBoxA(nullptr, message.c_str(), "CItemInfoMgr", 0);
    return false;
  }
  return true;
}

}  // namespace

void CaravanGuildMgrCreated(CGuildMgr& guildMgr) {
  guildMgr.m_maxEmblemSize = Get().emblemMaxSize;
}

void CaravanAccessoryNamesLoaded(CSession& session) {
  const int limit = Get().viewIdLimit;
  if (limit <= kClientViewIds) {
    return;
  }
  session.m_accessoryNames.resize(static_cast<std::size_t>(limit), kUnknownAccessory);
  for (int index = kClientViewIds; index < limit; ++index) {
    const char* name = nullptr;
    // The client stores what ReqAccName gives even when it is null; an id
    // accname does not list keeps the placeholder here instead.
    if (session.m_hotkeyScript->Call(std::string("ReqAccName"), "d>s", index, &name) && name != nullptr) {
      session.m_accessoryNames[static_cast<std::size_t>(index)] = name;
    }
  }
}

bool CaravanLoadBoneAnimation(GrannyAnimationLibrary& library, unsigned job, unsigned action) {
  if (!Get().no3DBoneLimit || job < kFirstBoneJob || job >= kLibraryJobs || action > kLastAction) {
    return false;
  }
  char path[MAX_PATH];
  std::snprintf(path, sizeof(path), "model\\3dmob_bone\\%u_%s.gr2", job, g_animationNames[action]);
  if (ResourceExists(path, false)) {
    library.Load(path, static_cast<int>(job), static_cast<int>(action));
  }
  return true;
}

bool CaravanHideTooManyVertices() {
  return Get().no3DBoneLimit;
}

bool CaravanEffectToolAllMaps() {
  return Get().effectToolAllMaps;
}

bool CaravanStateIconFromLubOnly(const char** fileName) {
  if (!Get().stateIconsFromLub) {
    return false;
  }
  if (*fileName != nullptr && **fileName == '\0') {
    *fileName = nullptr;
  }
  return true;
}

bool CaravanDeferItemInfo() {
  return Get().itemInfoPerServer;
}

void CaravanCharacterServerChosen() {
  if (!Get().itemInfoPerServer || g_itemInfoMgr == nullptr) {
    return;
  }
  // Choosing a server again reloads: clear the description lines first, or
  // the new file's lines would be added to the old ones. The names and other
  // fields are overwritten; ITEM_DESC points into m_items' strings, and
  // SetItemInfo below points it at the new ones before anything draws.
  for (auto& [id, data] : g_itemInfoMgr->m_items) {
    ITEM_DESC& desc = EnsureItemDescription(id, g_itemDescriptions);
    desc.identifiedDescription.clear();
    desc.unidentifiedDescription.clear();
    data.identifiedDescription.clear();
    data.unidentifiedDescription.clear();
  }
  if (LoadItemInfo(g_session.m_serverName)) {
    g_itemInfoMgr->SetItemInfo(g_itemDescriptions);
    PORT_LOG_INFO("DataTweaks: item info loaded for server '%s'", g_session.m_serverName.c_str());
  }
}

unsigned long CaravanCaptchaBufferSize(unsigned long size) {
  return Get().captchaBufferSize != kClientCaptchaBuffer ? Get().captchaBufferSize : size;
}

bool CaravanAiSkillGround(lua_State* state, int* results) {
  if (!Get().homunAiSkills) {
    return false;
  }
  *results = 0;
  const auto aid = static_cast<std::uint32_t>(luaL_checknumber(state, 1));
  int skillArgs[4];
  skillArgs[0] = static_cast<int>(luaL_checknumber(state, 3));
  skillArgs[1] = static_cast<int>(luaL_checknumber(state, 4));
  skillArgs[2] = static_cast<int>(luaL_checknumber(state, 5));
  skillArgs[3] = static_cast<int>(luaL_checknumber(state, 2));
  if (!IsAiActor(aid)) {
    return true;
  }
  CGameMode* mode = g_modeMgr.GetGameMode();
  if (CanAct(mode->scene->GetGameActorByAID(aid))) {
    mode->SendMsg(MM_USE_SKILL_TOGROUND, reinterpret_cast<std::intptr_t>(skillArgs), 0, 0, 0);
  }
  mode->SendMsg(MM_SETLOCKONMOUSE, 0, 0, 0, 0);
  return true;
}

bool CaravanAiSkillObject(lua_State* state, int* results) {
  if (!Get().homunAiSkills) {
    return false;
  }
  *results = 0;
  const auto aid = static_cast<std::uint32_t>(luaL_checknumber(state, 1));
  const auto level = static_cast<unsigned>(luaL_checknumber(state, 2));
  const auto skillId = static_cast<std::uint32_t>(luaL_checknumber(state, 3));
  const auto target = static_cast<std::uint32_t>(luaL_checknumber(state, 4));
  if (!IsAiActor(aid)) {
    return true;
  }
  CGameMode* mode = g_modeMgr.GetGameMode();
  CGameActor* targetActor = nullptr;
  if (target == g_session.m_aid) {
    targetActor = mode->scene->player;
  } else {
    targetActor = mode->scene->GetGameActorByAID(target);
    if (targetActor != nullptr) {
      const std::uint32_t flags = targetActor->GetStateFlags();
      if (IsInvisible(flags) || IsHiding(flags) || IsCloaking(flags)) {
        return true;
      }
    }
  }
  if (targetActor != nullptr && CanAct(mode->scene->GetGameActorByAID(aid))) {
    mode->SendMsg(MM_USE_SKILL, skillId, target, level, 0);
  }
  mode->SendMsg(MM_SETLOCKONMOUSE, 0, 0, 0, 0);
  if (IsSupportSkill(static_cast<int>(skillId))) {
    lua_pushnumber(state, 1.0);
    *results = 1;
  }
  return true;
}

#else

void CaravanGuildMgrCreated(CGuildMgr&) {}
void CaravanAccessoryNamesLoaded(CSession&) {}
bool CaravanLoadBoneAnimation(GrannyAnimationLibrary&, unsigned, unsigned) {
  return false;
}
bool CaravanHideTooManyVertices() {
  return false;
}
bool CaravanEffectToolAllMaps() {
  return false;
}
bool CaravanStateIconFromLubOnly(const char**) {
  return false;
}
bool CaravanDeferItemInfo() {
  return false;
}
void CaravanCharacterServerChosen() {}
unsigned long CaravanCaptchaBufferSize(unsigned long size) {
  return size;
}
bool CaravanAiSkillGround(lua_State*, int*) {
  return false;
}
bool CaravanAiSkillObject(lua_State*, int*) {
  return false;
}

#endif
