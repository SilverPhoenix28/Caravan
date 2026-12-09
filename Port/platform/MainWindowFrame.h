// How the client's main window is created, when CARAVAN_WINDOW_FRAME sets
// it at startup (before InitApp's CreateWindowExA). The CreateWindowExA shims
// (compat/windows/WindowImports.cpp, compat/linux/impl/User32.cpp) apply it
// to the first top-level window, which is InitApp's.
#pragma once

#include <string>

namespace port {

struct MainWindowFrame {
  std::string title;        // UTF-8; empty keeps the client's
  bool toolWindow = false;  // WS_EX_TOOLWINDOW (Windows only)
  bool systemMenu = false;  // WS_SYSMENU: minimize and close buttons (Windows; SDL windows have the WM's)
  bool borderless = false;  // a window at least the screen's size becomes a borderless one covering it
};

void SetMainWindowFrame(const MainWindowFrame& frame);

// Null when nothing was set.
const MainWindowFrame* GetMainWindowFrame();

}  // namespace port
