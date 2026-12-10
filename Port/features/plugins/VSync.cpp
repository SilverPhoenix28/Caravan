// CARAVAN_VSYNC, after the VSync plugin of rodecomp-plugins, for the Vulkan
// renderer. The client leaves D3DPRESENT_INTERVAL_DEFAULT, which the port's
// D3D9 device turns into a FIFO swapchain: each frame waits for the display's
// refresh.
// - Enabled (default on, as the game and the plugin do): the state at
//   startup. Off: frames are presented as soon as they are drawn, with
//   PresentMode "Mailbox" (Caravan's default: VK_PRESENT_MODE_MAILBOX_KHR,
//   the newest finished frame replaces the queued one; no tearing, the frame
//   rate is not capped) or "Immediate" (VK_PRESENT_MODE_IMMEDIATE_KHR, what
//   the plugin does on DirectX with a sync interval of 0: lowest latency, the
//   picture can tear). Each falls back to the other, then to FIFO
//   (vk::ChoosePresentMode; MoltenVK has no MAILBOX).
// - /vsync in the chat toggles it while the game runs; "/vsync on" and
//   "/vsync off" set it. Caravan's own command (not in the plugin): the
//   choice goes to vk::SetPresentModeOverride, and the renderer rebuilds its
//   swapchain at the next present (vk::PresentModeGeneration). It is not
//   saved; the next start uses Enabled again.
#include "features/plugins/PluginHooks.h"

#if defined(CARAVAN_VSYNC)
#include <cstdint>
#include <string>

#include "CaravanVSync.h"
#include "UI/Window/UIEnums.h"
#include "UI/Window/UIWindowMgr.h"
#include "features/BuiltInSettings.h"
#include "features/ChatCommands.h"
#include "platform/Log.h"
#include "render/vulkan/Swapchain.h"

namespace {

// The present mode used while vsync is off (PresentMode), and whether it is
// on now. Main thread only: set at startup and by /vsync.
port::vk::PresentModePreference g_offMode = port::vk::PresentModePreference::Mailbox;
bool g_on = true;

void Apply(bool on) {
  g_on = on;
  port::vk::SetPresentModeOverride(on ? port::vk::PresentModePreference::Fifo : g_offMode);
}

void PushChatLine(const char* text) {
  g_windowMgr.SendNotice(UIM_PUSHINTOCHATHISTORY, reinterpret_cast<std::intptr_t>(text), 0xFFFF, 0, 0, 0);
}

}  // namespace

void caravan::VSyncStarting() {
  const auto values = CARAVAN_BUILT_IN_SETTINGS(VSync);
  const std::string mode = caravan::PluginSettingString(values, "PresentMode", "Mailbox");
  const bool immediate = mode == "Immediate";
  if (!immediate && mode != "Mailbox") {
    PORT_LOG_WARN("VSync: unknown PresentMode \"%s\", using Mailbox", mode.c_str());
  }
  g_offMode = immediate ? port::vk::PresentModePreference::Immediate : port::vk::PresentModePreference::Mailbox;
  const bool on = caravan::PluginSettingBool(values, "Enabled", true);
  if (on) {
    // No override: the game's own choice (FIFO), until /vsync changes it.
    g_on = true;
    PORT_LOG_INFO("VSync: on, as the game does (/vsync toggles it)");
    return;
  }
  Apply(false);
  PORT_LOG_INFO("VSync: off (%s preferred; /vsync toggles it)", immediate ? "IMMEDIATE" : "MAILBOX");
}

int caravan::VSyncTalkType(const char* text) {
  switch (caravan::ParseOnOffCommand(text, "/vsync")) {
  case caravan::OnOffCommand::Toggle:
    return kTalkTypeVSyncToggle;
  case caravan::OnOffCommand::On:
    return kTalkTypeVSyncOn;
  case caravan::OnOffCommand::Off:
    return kTalkTypeVSyncOff;
  case caravan::OnOffCommand::None:
    break;
  }
  return 0;
}

bool caravan::VSyncExecute(int talkType) {
  if (talkType != kTalkTypeVSyncToggle && talkType != kTalkTypeVSyncOn && talkType != kTalkTypeVSyncOff) {
    return false;
  }
  Apply(talkType == kTalkTypeVSyncToggle ? !g_on : talkType == kTalkTypeVSyncOn);
  PORT_LOG_INFO("VSync: %s (/vsync)", g_on ? "on" : "off");
  PushChatLine(g_on ? "VSync on" : "VSync off");
  return true;
}

#else

void caravan::VSyncStarting() {}

int caravan::VSyncTalkType(const char*) {
  return 0;
}

bool caravan::VSyncExecute(int) {
  return false;
}

#endif
