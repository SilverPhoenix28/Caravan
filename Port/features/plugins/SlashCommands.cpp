// CARAVAN_SLASH_COMMANDS, after the SlashCommands plugin of rodecomp-plugins:
// - Who (default on): /w and /who show the online player count on every
//   service type, as a number. CGameMode::ExecuteTalkType answers "Invalid
//   command" on Taiwan, and CGameMode::SendMsg(MM_REQ_NUM_USER) sends nothing
//   on China, Malaysia and Singapore; the hook sends the request itself there
//   (WARP EnableWho). GetUserCountText, which turns the count into "few /
//   many users" text, gives the MSI_NUMPEOPLE number line instead.
// - HideBuildInfo (default on): /buildinfo prints an empty line instead of
//   "build : <date> - <time>"; the version lines stay, the serial empty, as
//   WARP HideBuildInfo leaves them.
// - UnknownCommands (default off, experimental): an unknown /command is sent
//   as a normal chat line (CSession::GetTalkType gives TT_NORMAL, offset 0)
//   instead of "Invalid command", so server-side commands work. SetOption
//   and FindServiceOption look option names up through GetTalkType and test
//   for TT_UNKNOWN; while they run (CaravanOptionLookupScope) the rewrite is
//   off.
// The two talk type hook points also carry Caravan's own commands, /vsync
// (CARAVAN_VSYNC) and /fps (CARAVAN_FPS_COUNTER), whichever capabilities are
// on: the outer functions at the end of this file ask those first, then the
// SlashCommands settings.
// WARP EnableShowName needs no hook here: CARAVAN_SERVICE_FIXES' ServiceFlags
// stores the name style flags on every service type.
#include "features/CaravanHooks.h"

#include "Client/Mode/CGameMode.h"
#include "UI/GameSettings/TalkType.h"
#include "features/plugins/PluginHooks.h"

namespace {

// Nesting depth of SetOption / FindServiceOption (main thread only): their
// option name lookups through GetTalkType must see the client's TT_UNKNOWN.
int g_optionLookups = 0;

}  // namespace

#if defined(CARAVAN_SLASH_COMMANDS)
#include <cstdint>
#include <cstdio>

#include "CaravanSlashCommands.h"
#include "Client/Mode/ModeMessage.h"
#include "Contents/Configuration/ServiceConfiguration.h"
#include "Contents/Configuration/ServiceEnums.h"
#include "Contents/Tables/MessageTable.h"
#include "Network/Connection/Connection.h"
#include "Network/Packets/PacketId.h"
#include "Resource/MSGSTRINGID.h"
#include "UI/Window/UIEnums.h"
#include "UI/Window/UIWindowMgr.h"
#include "features/BuiltInSettings.h"

namespace {

struct Settings {
  bool who = true;
  bool hideBuildInfo = true;
  bool unknownCommands = false;
};

const Settings& Get() {
  static const Settings settings = [] {
    const auto values = CARAVAN_BUILT_IN_SETTINGS(SlashCommands);
    Settings result;
    result.who = caravan::PluginSettingBool(values, "Who", true);
    result.hideBuildInfo = caravan::PluginSettingBool(values, "HideBuildInfo", true);
    result.unknownCommands = caravan::PluginSettingBool(values, "UnknownCommands", false);
    return result;
  }();
  return settings;
}

void PushChatLine(const char* text) {
  g_windowMgr.SendNotice(UIM_PUSHINTOCHATHISTORY, reinterpret_cast<std::intptr_t>(text), 0xFFFF, 0, 0, 0);
}

}  // namespace

static bool SlashCommandsExecute(CGameMode& mode, int talkType) {
  const Settings& settings = Get();
  if (settings.who && talkType == TT_REQ_NUM_USER) {
    if (g_serviceType == ServiceChina || g_serviceType == ServiceMalaysia || g_serviceType == ServiceSingapore) {
      const std::uint16_t packet = ID_CZ_REQ_USER_COUNT;
      GetRagConnection().Send(GetRagConnection().GetPacketSize(packet), &packet);
      return true;
    }
    if (g_serviceType == ServiceTaiwan) {
      mode.SendMsg(MM_REQ_NUM_USER, 0, 0, 0, 0);
      return true;
    }
  }
  if (settings.hideBuildInfo && talkType == TT_SHOW_BUILD_INFO) {
    char text[64];
    PushChatLine("");
    std::snprintf(text, sizeof(text), "ver : %d.%d.%d", 14, 2, 3);
    PushChatLine(text);
    PushChatLine("s/n : ");
    PushChatLine("verification : XXXXXXX");
    return true;
  }
  return false;
}

const char* CaravanUserCountText(unsigned short userCount) {
  if (!Get().who) {
    return nullptr;
  }
  static char text[128];
  std::snprintf(text, sizeof(text), LookupMessage(MSI_NUMPEOPLE), static_cast<int>(userCount));
  return text;
}

static int SlashCommandsTalkTypeOffset(const char* text, int* talkType, int offset) {
  if (Get().unknownCommands && *talkType == TT_UNKNOWN && text != nullptr && text[0] == '/') {
    *talkType = TT_NORMAL;
    return 0;
  }
  return offset;
}

#else

namespace {

bool SlashCommandsExecute(CGameMode&, int) {
  return false;
}

int SlashCommandsTalkTypeOffset(const char*, int*, int offset) {
  return offset;
}

}  // namespace

const char* CaravanUserCountText(unsigned short) {
  return nullptr;
}

#endif

bool CaravanExecuteTalkType(CGameMode& mode, int talkType) {
  return caravan::VSyncExecute(talkType) || caravan::FpsCounterExecute(talkType) ||
         SlashCommandsExecute(mode, talkType);
}

int CaravanTalkTypeOffset(const char* text, int* talkType, int offset) {
  if (g_optionLookups != 0 || *talkType != TT_UNKNOWN) {
    return offset;
  }
  for (const auto parse : {caravan::VSyncTalkType, caravan::FpsCounterTalkType}) {
    if (const int own = parse(text); own != 0) {
      *talkType = own;
      return -1;
    }
  }
  return SlashCommandsTalkTypeOffset(text, talkType, offset);
}

void CaravanBeginOptionLookup() {
  ++g_optionLookups;
}

void CaravanEndOptionLookup() {
  --g_optionLookups;
}
