// CARAVAN_CHAT_BOX_LIMITS, after the ChatBoxLimits plugin of
// rodecomp-plugins:
// - ChatBox, ChatRoomBox, WhisperBox (1-255, the game's 70) and NpcInputBox
//   (1-361, the game's 70): the maximum characters of the chat, chat room,
//   whisper and NPC text input boxes. Each OnCreate sets 70; the hook right
//   after that line gives the configured value. The caps fit the buffers the
//   text is copied into (256 bytes for chat rooms and whispers, 0x16A for
//   CGameMode::SendNpcInputText).
// - NpcDialog (2052-4096): the largest NPC dialog text (ZC_SAY_DIALOG /
//   ZC_SAY_DIALOG2) shown. CGameMode::ProcessIncomingPackets copies that text
//   into a 0x803-byte stack buffer without checking its length. A text that
//   does not fit is shown here instead, from a buffer of NpcDialog bytes,
//   cut to it (the plugin rewrites the packet in CConnection::ReadPacket to
//   reach the same point; Caravan has a hook at the two packet cases).
#include "features/CaravanHooks.h"

#include "Client/Mode/CGameMode.h"

#if defined(CARAVAN_CHAT_BOX_LIMITS)
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "CaravanChatBoxLimits.h"
#include "Contents/Configuration/ServiceConfiguration.h"
#include "Contents/Configuration/ServiceEnums.h"
#include "UI/Window/UIEnums.h"
#include "UI/Window/UIWindowMgr.h"
#include "UI/Window/WindowId.h"
#include "Utility/Text/LanguageCharset.h"
#include "features/BuiltInSettings.h"
#include "platform/Log.h"

namespace {

constexpr int kGameBox = 70;
constexpr unsigned kGameDialog = 0x803;  // the client's buffer, terminator included
constexpr unsigned kMaxDialog = 4096;

struct Settings {
  int boxes[4] = {kGameBox, kGameBox, kGameBox, kGameBox};  // CaravanInputBox order
  unsigned dialog = kGameDialog;                              // buffer size, terminator included
};

const Settings& Get() {
  static const Settings settings = [] {
    const auto values = CARAVAN_BUILT_IN_SETTINGS(ChatBoxLimits);
    Settings result;
    result.boxes[CaravanChatBox] = static_cast<int>(caravan::PluginSettingInt(values, "ChatBox", kGameBox, 1, 255));
    result.boxes[CaravanChatRoomBox] =
        static_cast<int>(caravan::PluginSettingInt(values, "ChatRoomBox", kGameBox, 1, 255));
    result.boxes[CaravanWhisperBox] =
        static_cast<int>(caravan::PluginSettingInt(values, "WhisperBox", kGameBox, 1, 255));
    result.boxes[CaravanNpcInputBox] =
        static_cast<int>(caravan::PluginSettingInt(values, "NpcInputBox", kGameBox, 1, 361));
    // NpcDialog is WARP's stack size: 2052 is the client's 0x803-byte buffer plus one.
    result.dialog = static_cast<unsigned>(caravan::PluginSettingInt(values, "NpcDialog", 2052, 2052, kMaxDialog)) - 1;
    PORT_LOG_INFO("ChatBoxLimits: chat %d, chat room %d, whisper %d, NPC input %d, NPC dialog %u bytes",
                  result.boxes[0], result.boxes[1], result.boxes[2], result.boxes[3], result.dialog + 1);
    return result;
  }();
  return settings;
}

#pragma pack(push, 1)
struct SayDialogHeader {
  std::int16_t packetType;
  std::uint16_t length;
  int npcId;
};
#pragma pack(pop)
static_assert(sizeof(SayDialogHeader) == 8);

}  // namespace

int CaravanInputBoxLimit(int box, int maximum) {
  return box >= 0 && box < 4 ? Get().boxes[box] : maximum;
}

bool CaravanShowSayDialog(CGameMode& mode, const unsigned char* packet, bool overlay) {
  SayDialogHeader header;
  std::memcpy(&header, packet, sizeof(header));
  const unsigned headerSize = overlay ? 9 : 8;
  if (header.length < headerSize) {
    return false;
  }
  const unsigned prefix = g_serviceType == ServiceGermany ? 3 : 0;
  unsigned length = header.length - headerSize;
  if (prefix + length < kGameDialog) {
    return false;  // fits the client's buffer: its own code shows it
  }
  const unsigned dialog = Get().dialog;
  if (prefix + length >= dialog) {
    length = dialog - 1 - prefix;
  }
  char text[kMaxDialog];
  if (prefix) {
    std::snprintf(text, sizeof(text), "|%02x", LanguageCharset(31));
  }
  std::memcpy(text + prefix, packet + headerSize, length);
  text[prefix + length] = 0;
  mode.isOnQuest = 1;
  mode.lastNaid = header.npcId;
  g_windowMgr.EnsureWindow(overlay ? WID_SAYDIALOGWND_OVERLAY : WID_SAYDIALOGWND)
      ->SendMsg(nullptr, UM_SETSAYDIALOG, reinterpret_cast<std::intptr_t>(text), header.npcId, 0, 0);
  return true;
}

#else

int CaravanInputBoxLimit(int, int maximum) {
  return maximum;
}

bool CaravanShowSayDialog(CGameMode&, const unsigned char*, bool) {
  return false;
}

#endif
