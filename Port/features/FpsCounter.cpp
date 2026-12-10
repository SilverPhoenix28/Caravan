// CARAVAN_FPS_COUNTER: the /fps chat command shows and hides a frame rate
// counter in the window's top-right corner; "/fps on" and "/fps off" set it.
// Hidden at start, not saved. The counter itself is the renderer's
// (render/vulkan/FpsOverlay.h): it counts presents and draws over the
// picture, so this unit only parses the command and flips the switch. The
// command reaches it through the SlashCommands hook points, like /vsync
// (features/plugins/PluginHooks.h).
#include "features/plugins/PluginHooks.h"

#if defined(CARAVAN_FPS_COUNTER)
#include <cstdint>

#include "UI/Window/UIEnums.h"
#include "UI/Window/UIWindowMgr.h"
#include "features/ChatCommands.h"
#include "platform/Log.h"
#include "render/vulkan/FpsOverlay.h"

int caravan::FpsCounterTalkType(const char* text) {
  switch (caravan::ParseOnOffCommand(text, "/fps")) {
  case caravan::OnOffCommand::Toggle:
    return kTalkTypeFpsToggle;
  case caravan::OnOffCommand::On:
    return kTalkTypeFpsOn;
  case caravan::OnOffCommand::Off:
    return kTalkTypeFpsOff;
  case caravan::OnOffCommand::None:
    break;
  }
  return 0;
}

bool caravan::FpsCounterExecute(int talkType) {
  if (talkType != kTalkTypeFpsToggle && talkType != kTalkTypeFpsOn && talkType != kTalkTypeFpsOff) {
    return false;
  }
  const bool visible = talkType == kTalkTypeFpsToggle ? !port::vk::FpsOverlayVisible() : talkType == kTalkTypeFpsOn;
  port::vk::SetFpsOverlayVisible(visible);
  PORT_LOG_INFO("FPS counter: %s (/fps)", visible ? "shown" : "hidden");
  g_windowMgr.SendNotice(UIM_PUSHINTOCHATHISTORY,
                         reinterpret_cast<std::intptr_t>(visible ? "FPS counter on" : "FPS counter off"), 0xFFFF, 0,
                         0, 0);
  return true;
}

#else

int caravan::FpsCounterTalkType(const char*) {
  return 0;
}

bool caravan::FpsCounterExecute(int) {
  return false;
}

#endif
