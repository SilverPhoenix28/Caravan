// CARAVAN_WINDOW_FRAME, after the WindowFrame plugin of rodecomp-plugins:
// - Title (default empty): the main window's title; empty keeps the game's.
// - MiniTitle (default off, Windows only): a tool window's small title bar.
// - SysMenu (default on): on Windows the minimize and close buttons and the
//   system menu (WS_SYSMENU); SDL windows on Linux and macOS have the window
//   manager's already. The plugin's resizable frame and maximize button
//   need the client's WindowProc rerouted and a renderer that follows the
//   window's size; they are not part of this capability.
// - Borderless (default off): a window the size of the screen or larger is
//   created without borders, covering exactly the screen (on Windows at its
//   real resolution on a scaled display, as WARP BorderlessFSW).
// The settings are handed to the CreateWindowExA shims at startup
// (platform/MainWindowFrame.h); InitApp's window is created after that.
#include "features/plugins/PluginHooks.h"

#if defined(CARAVAN_WINDOW_FRAME)
#include "CaravanWindowFrame.h"
#include "features/BuiltInSettings.h"
#include "platform/MainWindowFrame.h"

void caravan::WindowFrameStarting() {
  const auto values = CARAVAN_BUILT_IN_SETTINGS(WindowFrame);
  port::MainWindowFrame frame;
  frame.title = caravan::PluginSettingString(values, "Title", "");
  frame.toolWindow = caravan::PluginSettingBool(values, "MiniTitle", false);
  frame.systemMenu = caravan::PluginSettingBool(values, "SysMenu", true);
  frame.borderless = caravan::PluginSettingBool(values, "Borderless", false);
  port::SetMainWindowFrame(frame);
}

#else

void caravan::WindowFrameStarting() {}

#endif
