// CARAVAN_VSYNC, after the VSync plugin of rodecomp-plugins, for the Vulkan
// renderer. The client leaves D3DPRESENT_INTERVAL_DEFAULT, which the port's
// D3D9 device turns into a FIFO swapchain: each frame waits for the display's
// refresh. With Enabled off (Caravan's default; the plugin's is on), frames
// are presented as soon as they are drawn:
// - PresentMode "Mailbox" (Caravan's default): VK_PRESENT_MODE_MAILBOX_KHR,
//   the newest finished frame replaces the queued one. No tearing, and the
//   frame rate is not capped. Drivers without it (MoltenVK, some Linux
//   compositors) fall back to IMMEDIATE.
// - PresentMode "Immediate": VK_PRESENT_MODE_IMMEDIATE_KHR, what the plugin
//   does on DirectX (D3DPRESENT_INTERVAL_IMMEDIATE, DXGI sync interval 0):
//   lowest latency, the picture can tear. Falls back to MAILBOX.
// Either falls back to FIFO when the driver has neither
// (vk::ChoosePresentMode). The choice is made at startup
// (CaravanAfterServiceStrings), before the device exists, and kept by every
// swapchain rebuild.
#include "features/plugins/PluginHooks.h"

#if defined(CARAVAN_VSYNC)
#include <string>

#include "CaravanVSync.h"
#include "features/BuiltInSettings.h"
#include "platform/Log.h"
#include "render/vulkan/Swapchain.h"

void caravan::VSyncStarting() {
  const auto values = CARAVAN_BUILT_IN_SETTINGS(VSync);
  if (caravan::PluginSettingBool(values, "Enabled", false)) {
    PORT_LOG_INFO("VSync: on, as the game does");
    return;
  }
  const std::string mode = caravan::PluginSettingString(values, "PresentMode", "Mailbox");
  const bool immediate = mode == "Immediate";
  if (!immediate && mode != "Mailbox") {
    PORT_LOG_WARN("VSync: unknown PresentMode \"%s\", using Mailbox", mode.c_str());
  }
  port::vk::SetPresentModeOverride(immediate ? port::vk::PresentModePreference::Immediate
                                             : port::vk::PresentModePreference::Mailbox);
  PORT_LOG_INFO("VSync: off (%s preferred)", immediate ? "IMMEDIATE" : "MAILBOX");
}

#else

void caravan::VSyncStarting() {}

#endif
