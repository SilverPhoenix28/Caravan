// Windows: applies CARAVAN_WINDOW_FRAME (platform/MainWindowFrame.h) to the
// client's main window. InitApp calls CreateWindowExA directly, so, as in
// DialogImports.cpp, this file defines the import pointer
// `__imp_CreateWindowExA` and the client's call lands in the wrapper below.
// Every other window, and every call while no frame is set, goes to user32
// unchanged. Compiled into caravan directly (see RegistryImports.cpp).
//
// After the WindowFrame plugin of rodecomp-plugins, minus its WindowProc
// part: the plugin's SysMenu gives the window a resizable frame with a
// maximize button and reroutes the client's WM_GETMINMAXINFO, WM_NCHITTEST
// and system commands to make it work. Here SysMenu only adds WS_SYSMENU to
// InitApp's WS_CAPTION | WS_MINIMIZEBOX, which makes the minimize and close
// buttons (and the system menu) appear; the client already lets SC_MINIMIZE
// and SC_CLOSE through in a window.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <string>

#include "platform/Log.h"
#include "platform/MainWindowFrame.h"

namespace {

using CreateWindowFunction = HWND(WINAPI*)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE,
                                           LPVOID);

// The first top-level window the client creates is InitApp's main window.
std::atomic<bool> g_mainWindowCreated{false};

std::wstring Utf8ToWide(const std::string& text) {
  const int length = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
  std::wstring wide(length > 0 ? static_cast<std::size_t>(length) : 1u, L'\0');
  if (length > 0) {
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide.data(), length);
  }
  return wide;
}

HWND WINAPI PortCreateWindowExA(DWORD extendedStyle, LPCSTR className, LPCSTR title, DWORD style, int x, int y,
                                int width, int height, HWND parent, HMENU menu, HINSTANCE instance, LPVOID parameter) {
  static const auto real = reinterpret_cast<CreateWindowFunction>(
      reinterpret_cast<void*>(GetProcAddress(LoadLibraryA("user32.dll"), "CreateWindowExA")));
  const port::MainWindowFrame* frame = port::GetMainWindowFrame();
  const bool main = frame != nullptr && parent == nullptr && (style & WS_CHILD) == 0 &&
                    !g_mainWindowCreated.exchange(true);
  if (!main) {
    return real(extendedStyle, className, title, style, x, y, width, height, parent, menu, instance, parameter);
  }

  if (frame->toolWindow) {
    extendedStyle |= WS_EX_TOOLWINDOW;
  }
  bool borderless = false;
  if (frame->borderless) {
    // As WARP BorderlessFSW: DPI aware first, so the screen size is in real
    // pixels on a scaled display and the popup covers all of it.
    SetProcessDPIAware();
    const int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    const int screenHeight = GetSystemMetrics(SM_CYSCREEN);
    if (width >= screenWidth && height >= screenHeight) {
      style = WS_POPUP | WS_VISIBLE;
      x = 0;
      y = 0;
      width = screenWidth;
      height = screenHeight;
      borderless = true;
    }
  }
  if (frame->systemMenu && !borderless && style != WS_POPUP) {
    // WS_SYSMENU does not change the frame's size, so InitApp's outer size
    // still gives the same client area.
    style |= WS_SYSMENU;
  }
  PORT_LOG_INFO("WindowFrame: main window%s%s%s%s", frame->title.empty() ? "" : ", custom title",
                frame->toolWindow ? ", small title bar" : "", (style & WS_SYSMENU) != 0 ? ", system menu" : "",
                borderless ? ", borderless full screen" : "");
  HWND window = real(extendedStyle, className, title, style, x, y, width, height, parent, menu, instance, parameter);
  if (window != nullptr && !frame->title.empty()) {
    // The setting is UTF-8; the client's ANSI calls would read it as CP949.
    SetWindowTextW(window, Utf8ToWide(frame->title).c_str());
  }
  return window;
}

}  // namespace

extern "C" {
CreateWindowFunction __imp_CreateWindowExA = &PortCreateWindowExA;
}
