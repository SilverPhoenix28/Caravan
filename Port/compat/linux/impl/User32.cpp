// Linux: user32 on SDL3 - windows, the message queue, keyboard and mouse
// input, the cursor, the clipboard and message boxes.
//
// An HWND points at a WindowObject. A top-level window gets an SDL window
// (created hidden, shown by ShowWindow) unless SDL's video subsystem is not
// available or RODECOMP_HEADLESS=1; the client then runs without one (tests).
//
// Each thread has a message queue (PostThreadMessageA, the sound fade thread).
// PeekMessageA on the thread that owns SDL windows first drains SDL's events
// and turns them into the Win32 messages the client's WndProc expects
// (Client/Application/ApplicationWindow.cpp): WM_KEYDOWN/UP with virtual key
// codes, WM_CHAR from text input, mouse messages in client coordinates,
// WM_ACTIVATE on focus changes and WM_CLOSE when the window is closed.
#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <deque>
#include <iterator>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "Win32Internal.h"
#include "platform/VulkanLibrary.h"
#include "platform/Log.h"
#include "platform/MainWindowFrame.h"
#include "platform/MessageBoxFilter.h"
#include "platform/NoDestroy.h"

namespace port::win32 {

namespace {

struct WindowObject {
  static constexpr std::uint32_t kMagic = 0x57494E44;  // "WIND"
  std::uint32_t magic = kMagic;
  WNDPROC procedure = nullptr;
  std::string className;
  std::string title;
  DWORD style = 0;
  UINT classStyle = 0;  // WNDCLASS style (CS_DBLCLKS)
  HWND parent = nullptr;
  DWORD thread = 0;
  // Client area in screen coordinates.
  RECT rect{};
  bool visible = false;
  bool destroyed = false;
  SDL_Window* sdl = nullptr;
};

struct MessageQueue {
  std::deque<MSG> messages;
  bool quit = false;
  int quitCode = 0;
};

PORT_NO_DESTROY std::mutex g_mutex;  // guards everything below
// Process-lifetime state of the shims is allocated once and never destroyed:
// the client's own static destructors (PakRegistry unmapping its GRF view,
// ...) call into the shims after main() returns, in an order C++ leaves
// unspecified across files.
std::map<std::string, WNDCLASSA>& Classes() {
  static auto& value = *new std::map<std::string, WNDCLASSA>;
  return value;
}
std::vector<WindowObject*>& Windows() {
  static auto& value = *new std::vector<WindowObject*>;
  return value;
}
std::unordered_map<DWORD, MessageQueue>& Queues() {
  static auto& value = *new std::unordered_map<DWORD, MessageQueue>;
  return value;
}
ATOM g_nextAtom = 0xC000;
DWORD g_guiThread = 0;  // the thread whose PeekMessage pumps SDL
bool g_sdlTried = false;
bool g_sdlReady = false;

// Input state (GUI thread only).
BYTE g_keys[256];  // bit 7: down, bit 0: toggled
POINT g_mouse{};   // last mouse position, client coordinates of the main window
HWND g_capture = nullptr;
HWND g_focus = nullptr;
int g_cursorCount = 0;  // ShowCursor's display counter
int g_arrowCursor;      // LoadCursorA's handle for every system cursor
HCURSOR g_cursor = reinterpret_cast<HCURSOR>(&g_arrowCursor);  // the class cursor (IDC_ARROW)

// Windows shows the system cursor only while the display counter is >= 0 and
// a cursor is set; the client hides it both ways (SetCursor(nullptr) on
// WM_SETCURSOR when windowed, ShowCursor(FALSE) when fullscreen) and draws
// its own.
void ApplyCursor() {
  if (!g_sdlReady) {
    return;
  }
  if (g_cursorCount >= 0 && g_cursor != nullptr) {
    SDL_ShowCursor();
  } else {
    SDL_HideCursor();
  }
}
std::string& ClipboardText() {
  static auto& value = *new std::string;
  return value;
}
HGLOBAL g_clipboardData = nullptr;

// The code page of the client's text (platform/TextInput.h). Atomic: set on
// the main thread before the window exists, read by the event pump.
std::atomic<UINT> g_clientTextCodePage{CP_ACP};

std::string Utf8ToClientText(std::string_view text) {
  return FromWide(g_clientTextCodePage.load(), Utf8ToWide(text));
}

std::string ClientTextToUtf8(std::string_view text) {
  return WideToUtf8(ToWide(g_clientTextCodePage.load(), text));
}

std::string Lower(std::string text) {
  for (char& c : text) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return text;
}

WindowObject* FromHwnd(HWND window) {
  auto* object = reinterpret_cast<WindowObject*>(window);
  std::lock_guard lock(g_mutex);
  for (WindowObject* known : Windows()) {
    if (known == object) {
      return object->destroyed ? nullptr : object;
    }
  }
  return nullptr;
}

HWND ToHwnd(WindowObject* object) {
  return reinterpret_cast<HWND>(object);
}

// The Windows taskbar ("Shell_TrayWnd"). InitApp (Launcher.cpp) asks for its
// rectangle when the window is at least as large as the screen, to shrink the
// window by the taskbar, and reads that RECT even when FindWindowA found
// nothing: it is then uninitialised stack. With Clang the garbage made the
// window 1565571611 pixels wide, and the swapchain then failed ("Cannot init
// d3d OR grf file has problem") or aborted. The client cannot be fixed
// without changing the matching build, so the taskbar exists here as a
// handle only FindWindowA and GetWindowRect know: an empty rectangle, which
// makes the client leave the window size alone. It is not a WindowObject, so
// nothing else (enumeration, messages) sees it.
const char g_trayWindowTag = 0;
HWND TrayHwnd() {
  return reinterpret_cast<HWND>(const_cast<char*>(&g_trayWindowTag));
}

bool EnsureSdl() {
  if (g_sdlTried) {
    return g_sdlReady;
  }
  g_sdlTried = true;
  const char* headless = std::getenv("RODECOMP_HEADLESS");
  if (headless != nullptr && headless[0] == '1') {
    PORT_LOG_INFO("RODECOMP_HEADLESS=1: running without a window");
    return false;
  }
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
    PORT_LOG_WARN("SDL video unavailable (%s): running without a window", SDL_GetError());
    return false;
  }
  g_sdlReady = true;
  PORT_LOG_INFO("SDL video driver '%s'", SDL_GetCurrentVideoDriver());
  return true;
}

WindowObject* MainWindow() {
  for (WindowObject* window : Windows()) {
    if (!window->destroyed && window->sdl != nullptr) {
      return window;
    }
  }
  for (WindowObject* window : Windows()) {
    if (!window->destroyed && window->parent == nullptr) {
      return window;
    }
  }
  return nullptr;
}

WindowObject* FromSdlId(SDL_WindowID id) {
  for (WindowObject* window : Windows()) {
    if (!window->destroyed && window->sdl != nullptr && SDL_GetWindowID(window->sdl) == id) {
      return window;
    }
  }
  return nullptr;
}

void Post(DWORD thread, HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
  MSG msg{};
  msg.hwnd = window;
  msg.message = message;
  msg.wParam = wParam;
  msg.lParam = lParam;
  msg.time = static_cast<DWORD>(MonotonicMilliseconds());
  msg.pt = g_mouse;
  Queues()[thread].messages.push_back(msg);
}

// Client pixels per SDL window point. The client lays its UI out in pixels
// and is not DPI-aware, so by default one client pixel is one point, as
// Windows does for such programs: a 1024x768 client fills a 1024x768-point
// window and its back buffer is scaled to the Retina/HiDPI swapchain at
// present. RODECOMP_HIDPI=1 maps client pixels to physical pixels instead
// (sharper, but the UI is drawn at 1/density of its size).
bool NativePixels() {
  static const bool value = [] {
    const char* setting = std::getenv("RODECOMP_HIDPI");
    return setting != nullptr && setting[0] == '1';
  }();
  return value;
}

float ClientScale(SDL_Window* window) {
  return window != nullptr && NativePixels() ? SDL_GetWindowPixelDensity(window) : 1.0f;
}

// Client-area origin of a window in screen coordinates, kept current from SDL.
void RefreshRect(WindowObject* window) {
  if (window->sdl == nullptr) {
    return;
  }
  int x = 0, y = 0, w = 0, h = 0;
  SDL_GetWindowPosition(window->sdl, &x, &y);
  if (NativePixels()) {
    SDL_GetWindowSizeInPixels(window->sdl, &w, &h);
  } else {
    SDL_GetWindowSize(window->sdl, &w, &h);
  }
  window->rect = RECT{x, y, x + w, y + h};
}

// --- SDL keyboard -> virtual keys -------------------------------------------------------

int VirtualKey(const SDL_KeyboardEvent& key) {
  const SDL_Keycode code = key.key;
  if (code >= 'a' && code <= 'z') return static_cast<int>(code - 'a' + 'A');
  if (code >= '0' && code <= '9') return static_cast<int>(code);
  switch (key.scancode) {
    case SDL_SCANCODE_RETURN: return VK_RETURN;
    case SDL_SCANCODE_ESCAPE: return VK_ESCAPE;
    case SDL_SCANCODE_BACKSPACE: return VK_BACK;
    case SDL_SCANCODE_TAB: return VK_TAB;
    case SDL_SCANCODE_SPACE: return 0x20;
    case SDL_SCANCODE_MINUS: return VK_OEM_MINUS;
    case SDL_SCANCODE_EQUALS: return 0xBB;        // VK_OEM_PLUS
    case SDL_SCANCODE_LEFTBRACKET: return 0xDB;   // VK_OEM_4
    case SDL_SCANCODE_RIGHTBRACKET: return 0xDD;  // VK_OEM_6
    case SDL_SCANCODE_BACKSLASH: return 0xDC;     // VK_OEM_5
    case SDL_SCANCODE_SEMICOLON: return VK_OEM_1;
    case SDL_SCANCODE_APOSTROPHE: return 0xDE;    // VK_OEM_7
    case SDL_SCANCODE_GRAVE: return 0xC0;         // VK_OEM_3
    case SDL_SCANCODE_COMMA: return VK_OEM_COMMA;
    case SDL_SCANCODE_PERIOD: return VK_OEM_PERIOD;
    case SDL_SCANCODE_SLASH: return VK_OEM_2;
    case SDL_SCANCODE_CAPSLOCK: return VK_CAPITAL;
    case SDL_SCANCODE_PRINTSCREEN: return VK_SNAPSHOT;
    case SDL_SCANCODE_SCROLLLOCK: return VK_SCROLL;
    case SDL_SCANCODE_PAUSE: return 0x13;
    case SDL_SCANCODE_INSERT: return VK_INSERT;
    case SDL_SCANCODE_HOME: return VK_HOME;
    case SDL_SCANCODE_PAGEUP: return VK_PRIOR;
    case SDL_SCANCODE_DELETE: return VK_DELETE;
    case SDL_SCANCODE_END: return VK_END;
    case SDL_SCANCODE_PAGEDOWN: return VK_NEXT;
    case SDL_SCANCODE_RIGHT: return VK_RIGHT;
    case SDL_SCANCODE_LEFT: return VK_LEFT;
    case SDL_SCANCODE_DOWN: return VK_DOWN;
    case SDL_SCANCODE_UP: return VK_UP;
    case SDL_SCANCODE_NUMLOCKCLEAR: return 0x90;
    case SDL_SCANCODE_KP_DIVIDE: return 0x6F;
    case SDL_SCANCODE_KP_MULTIPLY: return 0x6A;
    case SDL_SCANCODE_KP_MINUS: return 0x6D;
    case SDL_SCANCODE_KP_PLUS: return 0x6B;
    case SDL_SCANCODE_KP_ENTER: return VK_RETURN;
    case SDL_SCANCODE_KP_PERIOD: return 0x6E;
    case SDL_SCANCODE_LCTRL:
    case SDL_SCANCODE_RCTRL: return VK_CONTROL;
    case SDL_SCANCODE_LSHIFT:
    case SDL_SCANCODE_RSHIFT: return VK_SHIFT;
    case SDL_SCANCODE_LALT:
    case SDL_SCANCODE_RALT: return VK_MENU;
    case SDL_SCANCODE_LGUI: return 0x5B;
    case SDL_SCANCODE_RGUI: return 0x5C;
    case SDL_SCANCODE_APPLICATION: return 0x5D;
    case SDL_SCANCODE_LANG1: return 0x15;  // VK_HANGUL
    case SDL_SCANCODE_LANG2: return 0x19;  // VK_HANJA
    default: break;
  }
  if (key.scancode >= SDL_SCANCODE_F1 && key.scancode <= SDL_SCANCODE_F12) {
    return VK_F1 + (key.scancode - SDL_SCANCODE_F1);
  }
  if (key.scancode >= SDL_SCANCODE_KP_1 && key.scancode <= SDL_SCANCODE_KP_9) {
    return 0x61 + (key.scancode - SDL_SCANCODE_KP_1);  // VK_NUMPAD1..9
  }
  if (key.scancode == SDL_SCANCODE_KP_0) {
    return 0x60;
  }
  return 0;
}

bool IsExtendedKey(SDL_Scancode scancode) {
  switch (scancode) {
    case SDL_SCANCODE_RCTRL:
    case SDL_SCANCODE_RALT:
    case SDL_SCANCODE_INSERT:
    case SDL_SCANCODE_DELETE:
    case SDL_SCANCODE_HOME:
    case SDL_SCANCODE_END:
    case SDL_SCANCODE_PAGEUP:
    case SDL_SCANCODE_PAGEDOWN:
    case SDL_SCANCODE_LEFT:
    case SDL_SCANCODE_RIGHT:
    case SDL_SCANCODE_UP:
    case SDL_SCANCODE_DOWN:
    case SDL_SCANCODE_KP_ENTER:
    case SDL_SCANCODE_KP_DIVIDE: return true;
    default: return false;
  }
}

WPARAM MouseKeyFlags() {
  WPARAM flags = 0;
  if ((g_keys[VK_LBUTTON] & 0x80) != 0) flags |= MK_LBUTTON;
  if ((g_keys[VK_RBUTTON] & 0x80) != 0) flags |= MK_RBUTTON;
  if ((g_keys[VK_MBUTTON] & 0x80) != 0) flags |= MK_MBUTTON;
  if ((g_keys[VK_SHIFT] & 0x80) != 0) flags |= MK_SHIFT;
  if ((g_keys[VK_CONTROL] & 0x80) != 0) flags |= MK_CONTROL;
  return flags;
}

void SetKey(int vk, bool down) {
  if (vk <= 0 || vk > 255) return;
  if (down && (g_keys[vk] & 0x80) == 0) {
    g_keys[vk] ^= 0x01;  // toggle on each press, like caps lock
  }
  g_keys[vk] = static_cast<BYTE>((g_keys[vk] & 0x01) | (down ? 0x80 : 0));
}

// Client coordinates (pixels) from SDL window coordinates (points).
POINT ToClient(SDL_Window* window, float x, float y) {
  const float density = ClientScale(window);
  return POINT{static_cast<LONG>(x * density), static_cast<LONG>(y * density)};
}

// The client samples the mouse buttons once per frame (CMouse::Update) after
// draining every queued message, so a press and its release delivered in the
// same drain would leave no trace: a trackpad tap is a few milliseconds
// long. A release is held back until the client has run a frame since the
// press; the events after it wait in SDL's queue, so the order is kept.
std::vector<SDL_Event>& HeldEvents() {
  static auto& value = *new std::vector<SDL_Event>;
  return value;
}
bool g_pressedThisFrame[3] = {};  // left, right, middle; g_mutex held

// Whether the last keyboard event was a key-down that no text has followed
// yet: SDL sends a typed letter's text right after its key-down, before any
// key-up. g_mutex held.
// On Windows every WM_CHAR follows a WM_KEYDOWN (the letter's key, or
// VK_PROCESSKEY when an IME composed it), and the client relies on that:
// UIWindowMgr::ProcessKeyDown recomputes imeInputActive on each key-down,
// and the WM_CHAR handler drops the character while it is 0. SDL may deliver
// text with no key event of its own: a dead-key letter ("´" then "e") on
// macOS, anything an IBus / XIM input method commits on Linux. The character
// was then judged by the previous key, typically the Enter that sent the
// last chat line, and a line starting with "é" lost its first letter until
// some other key went down. See Translate's SDL_EVENT_TEXT_INPUT.
bool g_keyDownSinceText = false;

int ButtonIndex(Uint8 button) {
  switch (button) {
    case SDL_BUTTON_LEFT: return 0;
    case SDL_BUTTON_RIGHT: return 1;
    case SDL_BUTTON_MIDDLE: return 2;
    default: return -1;
  }
}

// Turns one SDL event into messages on the GUI thread's queue. g_mutex held.
void Translate(const SDL_Event& event) {
  const DWORD thread = g_guiThread;
  WindowObject* main = MainWindow();
  switch (event.type) {
    case SDL_EVENT_QUIT:
      if (main != nullptr) Post(thread, ToHwnd(main), WM_CLOSE, 0, 0);
      break;
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
      if (WindowObject* window = FromSdlId(event.window.windowID)) Post(thread, ToHwnd(window), WM_CLOSE, 0, 0);
      break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
    case SDL_EVENT_WINDOW_FOCUS_LOST:
      if (WindowObject* window = FromSdlId(event.window.windowID)) {
        const bool active = event.type == SDL_EVENT_WINDOW_FOCUS_GAINED;
        Post(thread, ToHwnd(window), WM_NCACTIVATE, active ? 1 : 0, 0);
        Post(thread, ToHwnd(window), WM_ACTIVATE, active ? WA_ACTIVE : WA_INACTIVE, 0);
        if (!active) {
          // Keys held while the window loses focus never see their key-up.
          std::memset(g_keys, 0, sizeof(g_keys));
        }
      }
      break;
    case SDL_EVENT_WINDOW_MOVED:
      if (WindowObject* window = FromSdlId(event.window.windowID)) {
        RefreshRect(window);
        Post(thread, ToHwnd(window), WM_MOVE, 0, MAKELPARAM(window->rect.left, window->rect.top));
      }
      break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
      if (WindowObject* window = FromSdlId(event.window.windowID)) {
        RefreshRect(window);
        Post(thread, ToHwnd(window), WM_SIZE, 0, MAKELPARAM(event.window.data1, event.window.data2));
      }
      break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: {
      WindowObject* window = FromSdlId(event.key.windowID);
      if (window == nullptr) window = main;
      if (window == nullptr) break;
      const int vk = VirtualKey(event.key);
      if (vk == 0) break;
      const bool down = event.type == SDL_EVENT_KEY_DOWN;
      const bool wasDown = (g_keys[vk] & 0x80) != 0;
      SetKey(vk, down);
      // lParam: repeat count, scan code, extended flag, previous state, transition.
      LPARAM lParam = 1 | (static_cast<LPARAM>(event.key.raw & 0xFF) << 16);
      if (IsExtendedKey(event.key.scancode)) lParam |= 1L << 24;
      if (down ? wasDown : true) lParam |= 1L << 30;
      if (!down) lParam |= static_cast<LPARAM>(1u << 31);
      // Keys pressed with Alt held, and F10, are "system" keys on Windows.
      const bool alt = (g_keys[VK_MENU] & 0x80) != 0;
      const bool system = vk == VK_F10 || vk == VK_MENU || (alt && (g_keys[VK_CONTROL] & 0x80) == 0);
      if (alt) lParam |= 1L << 29;
      const UINT message = down ? (system ? WM_SYSKEYDOWN : WM_KEYDOWN) : (system ? WM_SYSKEYUP : WM_KEYUP);
      Post(thread, ToHwnd(window), message, static_cast<WPARAM>(vk), lParam);
      g_keyDownSinceText = down;
      break;
    }
    case SDL_EVENT_TEXT_INPUT: {
      WindowObject* window = FromSdlId(event.text.windowID);
      if (window == nullptr) window = main;
      if (window == nullptr || event.text.text == nullptr) break;
      // ANSI windows receive a double-byte character as two WM_CHAR bytes,
      // in the client's text code page (1252 for Brazil, so "é" is 0xE9).
      const std::string ansi = Utf8ToClientText(event.text.text);
      if (!g_keyDownSinceText && !ansi.empty()) {
        // Text without its key press (see g_keyDownSinceText): give it one,
        // as Windows' SendInput does for text with no key. VK_PACKET is
        // bound to no hotkey and ignored by the edit controls, and unlike
        // VK_PROCESSKEY it does not reach the Taiwanese input's ProcessKey.
        constexpr WPARAM kVkPacket = 0xE7;
        Post(thread, ToHwnd(window), WM_KEYDOWN, kVkPacket, 1);
        Post(thread, ToHwnd(window), WM_KEYUP, kVkPacket, 1 | (1L << 30) | static_cast<LPARAM>(1u << 31));
      }
      g_keyDownSinceText = false;
      for (char c : ansi) {
        Post(thread, ToHwnd(window), WM_CHAR, static_cast<unsigned char>(c), 1);
      }
      break;
    }
    case SDL_EVENT_MOUSE_MOTION: {
      WindowObject* window = FromSdlId(event.motion.windowID);
      if (window == nullptr) break;
      g_mouse = ToClient(window->sdl, event.motion.x, event.motion.y);
      // Windows sends WM_SETCURSOR before each mouse message over a window.
      Post(thread, ToHwnd(window), WM_SETCURSOR, reinterpret_cast<WPARAM>(ToHwnd(window)), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
      Post(thread, ToHwnd(window), WM_MOUSEMOVE, MouseKeyFlags(), MAKELPARAM(g_mouse.x, g_mouse.y));
      break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
      WindowObject* window = FromSdlId(event.button.windowID);
      if (window == nullptr) break;
      g_mouse = ToClient(window->sdl, event.button.x, event.button.y);
      const bool down = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
      if (down && ButtonIndex(event.button.button) >= 0) {
        g_pressedThisFrame[ButtonIndex(event.button.button)] = true;
      }
      // Windows sends WM_*BUTTONDBLCLK only to classes with CS_DBLCLKS; the
      // client's has none and counts two WM_*BUTTONDOWN itself.
      const bool twice = down && (window->classStyle & CS_DBLCLKS) != 0 && event.button.clicks >= 2 && event.button.clicks % 2 == 0;
      UINT message = 0;
      switch (event.button.button) {
        case SDL_BUTTON_LEFT:
          SetKey(VK_LBUTTON, down);
          message = down ? (twice ? WM_LBUTTONDBLCLK : WM_LBUTTONDOWN) : WM_LBUTTONUP;
          break;
        case SDL_BUTTON_RIGHT:
          SetKey(VK_RBUTTON, down);
          message = down ? (twice ? WM_RBUTTONDBLCLK : WM_RBUTTONDOWN) : WM_RBUTTONUP;
          break;
        case SDL_BUTTON_MIDDLE:
          SetKey(VK_MBUTTON, down);
          message = down ? (twice ? WM_MBUTTONDBLCLK : WM_MBUTTONDOWN) : WM_MBUTTONUP;
          break;
        default:
          break;
      }
      if (message != 0) {
        Post(thread, ToHwnd(window), message, MouseKeyFlags(), MAKELPARAM(g_mouse.x, g_mouse.y));
      }
      break;
    }
    case SDL_EVENT_MOUSE_WHEEL: {
      WindowObject* window = FromSdlId(event.wheel.windowID);
      if (window == nullptr) break;
      float amount = event.wheel.y;
      if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) amount = -amount;
      const auto delta = static_cast<short>(amount * 120.0f);
      if (delta == 0) break;
      // WM_MOUSEWHEEL carries screen coordinates.
      const POINT screen{window->rect.left + g_mouse.x, window->rect.top + g_mouse.y};
      Post(thread, ToHwnd(window), WM_MOUSEWHEEL, MAKEWPARAM(MouseKeyFlags(), static_cast<WORD>(delta)),
           MAKELPARAM(screen.x, screen.y));
      break;
    }
    default:
      break;
  }
}

bool MustWaitForFrame(const SDL_Event& event) {
  if (event.type != SDL_EVENT_MOUSE_BUTTON_UP) {
    return false;
  }
  const int index = ButtonIndex(event.button.button);
  return index >= 0 && g_pressedThisFrame[index];
}

void PumpSdl() {
  if (!g_sdlReady) {
    return;
  }
  {
    std::lock_guard lock(g_mutex);
    std::vector<SDL_Event>& held = HeldEvents();
    std::size_t replayed = 0;
    while (replayed < held.size() && !MustWaitForFrame(held[replayed])) {
      Translate(held[replayed]);
      ++replayed;
    }
    held.erase(held.begin(), held.begin() + static_cast<std::ptrdiff_t>(replayed));
    if (!held.empty()) {
      return;
    }
  }
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    std::lock_guard lock(g_mutex);
    if (MustWaitForFrame(event)) {
      HeldEvents().push_back(event);
      return;
    }
    Translate(event);
  }
}

bool Matches(const MSG& msg, HWND window, UINT filterMin, UINT filterMax) {
  if (window != nullptr && msg.hwnd != window) {
    return false;
  }
  if (filterMin == 0 && filterMax == 0) {
    return true;
  }
  return msg.message >= filterMin && msg.message <= filterMax;
}

}  // namespace

::SDL_Window* SdlWindowFromHwnd(HWND window) {
  WindowObject* object = FromHwnd(window);
  return object != nullptr ? object->sdl : nullptr;
}

// Exclusive fullscreen at the closest display mode (render/d3d9 calls it for
// Direct3D 9 fullscreen devices), or back to a window.
bool SetExclusiveFullscreen(HWND window, int width, int height, int refreshRate, bool enable) {
  WindowObject* object = FromHwnd(window);
  if (object == nullptr || object->sdl == nullptr) {
    return false;
  }
  if (!enable) {
    return SDL_SetWindowFullscreen(object->sdl, false);
  }
  SDL_DisplayMode mode{};
  if (!SDL_GetClosestFullscreenDisplayMode(SDL_GetDisplayForWindow(object->sdl), width, height, static_cast<float>(refreshRate), false,
                                           &mode)) {
    PORT_LOG_WARN("No %dx%d display mode (%s): fullscreen at the desktop mode", width, height, SDL_GetError());
    SDL_SetWindowFullscreenMode(object->sdl, nullptr);
  } else {
    SDL_SetWindowFullscreenMode(object->sdl, &mode);
  }
  const bool ok = SDL_SetWindowFullscreen(object->sdl, true);
  if (ok) {
    PORT_LOG_INFO("Fullscreen: %dx%d", mode.w != 0 ? mode.w : width, mode.h != 0 ? mode.h : height);
  }
  return ok;
}

}  // namespace port::win32

namespace port {

void SetClientTextCodePage(unsigned codePage) {
  win32::g_clientTextCodePage = codePage;
  PORT_LOG_INFO("Typed text: code page %u", win32::ResolveCodePage(codePage));
}

}  // namespace port

using namespace port::win32;

extern "C" {

// --- classes and windows ----------------------------------------------------------------

ATOM RegisterClassA(const WNDCLASSA* windowClass) {
  if (windowClass == nullptr || windowClass->lpszClassName == nullptr) {
    SetLastError(kErrorInvalidParameter);
    return 0;
  }
  std::lock_guard lock(g_mutex);
  Classes()[Lower(windowClass->lpszClassName)] = *windowClass;
  return g_nextAtom++;
}

HWND CreateWindowExA(DWORD, LPCSTR className, LPCSTR windowName, DWORD style, int x, int y, int width, int height, HWND parent,
                     HMENU, HINSTANCE, LPVOID) {
  auto* window = new WindowObject;
  {
    std::lock_guard lock(g_mutex);
    const auto found = className != nullptr ? Classes().find(Lower(className)) : Classes().end();
    if (found == Classes().end()) {
      // Common controls (the browser's toolbar, "ROWebBrowser") have no class
      // here; they get an inert window.
      PORT_LOG_DEBUG("CreateWindowExA: class '%s' is not registered, the window does nothing", className != nullptr ? className : "");
    } else {
      window->procedure = found->second.lpfnWndProc;
      window->classStyle = found->second.style;
    }
    window->className = className != nullptr ? className : "";
    window->title = windowName != nullptr ? windowName : "";
    window->style = style;
    window->parent = parent;
    window->thread = CurrentThreadId();
    const int left = x == static_cast<int>(0x80000000) ? 0 : x;  // CW_USEDEFAULT
    const int top = y == static_cast<int>(0x80000000) ? 0 : y;
    window->rect = RECT{left, top, left + std::max(width, 1), top + std::max(height, 1)};
    Windows().push_back(window);
  }

  // The client's main window is the first registered top-level window; only
  // it gets an SDL window (the browser windows stay inert).
  const bool topLevel = parent == nullptr && window->procedure != nullptr;
  if (topLevel && EnsureSdl()) {
    std::lock_guard lock(g_mutex);
    bool hasSdl = false;
    for (WindowObject* other : Windows()) {
      hasSdl = hasSdl || (other != window && other->sdl != nullptr && !other->destroyed);
    }
    if (!hasSdl) {
      port::VulkanLibraryPath();  // macOS: tells SDL which Vulkan library to load
      std::string title = AnsiToUtf8(window->title);
      SDL_WindowFlags flags = SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY;
      // CARAVAN_WINDOW_FRAME: its title, and a borderless window covering the
      // screen when the client asks for one at least that large (SDL sizes
      // and display bounds are both in points). Window decorations, and so
      // the minimize and close buttons, are the window manager's here.
      SDL_Rect screen{};
      bool borderless = false;
      if (const port::MainWindowFrame* frame = port::GetMainWindowFrame()) {
        if (!frame->title.empty()) {
          title = frame->title;
        }
        if (frame->borderless && SDL_GetDisplayBounds(SDL_GetPrimaryDisplay(), &screen) && width >= screen.w &&
            height >= screen.h) {
          flags |= SDL_WINDOW_BORDERLESS;
          width = screen.w;
          height = screen.h;
          borderless = true;
        }
      }
      window->sdl = SDL_CreateWindow(title.c_str(), std::max(width, 1), std::max(height, 1), flags);
      if (window->sdl != nullptr && borderless) {
        SDL_SetWindowPosition(window->sdl, screen.x, screen.y);
      }
      if (window->sdl == nullptr) {
        PORT_LOG_WARN("SDL_CreateWindow failed (%s): running without a window", SDL_GetError());
      } else {
        g_guiThread = window->thread;
        SDL_StartTextInput(window->sdl);
        RefreshRect(window);
        // The client's input object (CLanguageBase) is built before
        // InitializeLanguage sets g_textCodePage, so its code page stays 0
        // (the ANSI code page, 949 here) until a WM_INPUTLANGCHANGE; its
        // cursor and Backspace would then take "éa" for one double-byte
        // character. The client only reads the layout (lParam).
        const HKL layout = GetKeyboardLayout(0);
        Post(window->thread, ToHwnd(window), WM_INPUTLANGCHANGE, DEFAULT_CHARSET, reinterpret_cast<LPARAM>(layout));
      }
    }
  }
  if (g_guiThread == 0 && topLevel) {
    g_guiThread = window->thread;
  }

  // WM_CREATE: the client's handlers ignore lParam (the CREATESTRUCT).
  if (window->procedure != nullptr) {
    window->procedure(ToHwnd(window), WM_CREATE, 0, 0);
  }
  SetLastError(0);
  return ToHwnd(window);
}

BOOL DestroyWindow(HWND hwnd) {
  WindowObject* window = FromHwnd(hwnd);
  if (window == nullptr) {
    SetLastError(1400);  // ERROR_INVALID_WINDOW_HANDLE
    return FALSE;
  }
  if (window->procedure != nullptr) {
    window->procedure(hwnd, WM_DESTROY, 0, 0);
  }
  std::lock_guard lock(g_mutex);
  if (window->sdl != nullptr) {
    SDL_DestroyWindow(window->sdl);
    window->sdl = nullptr;
  }
  // The object stays allocated (marked destroyed) so stale HWNDs are detected.
  window->destroyed = true;
  return TRUE;
}

BOOL CloseWindow(HWND hwnd) {
  WindowObject* window = FromHwnd(hwnd);
  if (window != nullptr && window->sdl != nullptr) {
    SDL_MinimizeWindow(window->sdl);
  }
  return window != nullptr ? TRUE : FALSE;
}

BOOL ShowWindow(HWND hwnd, int command) {
  WindowObject* window = FromHwnd(hwnd);
  if (window == nullptr) {
    return FALSE;
  }
  const BOOL wasVisible = window->visible ? TRUE : FALSE;
  window->visible = command != 0;  // SW_HIDE
  if (window->sdl != nullptr) {
    if (command == 0) {
      SDL_HideWindow(window->sdl);
    } else {
      SDL_ShowWindow(window->sdl);
      if (command == SW_MINIMIZE || command == 2 || command == 7) {  // SW_SHOWMINIMIZED, SW_SHOWMINNOACTIVE
        SDL_MinimizeWindow(window->sdl);
      } else if (command == SW_MAXIMIZE) {
        SDL_MaximizeWindow(window->sdl);
      } else if (command == 9) {  // SW_RESTORE
        SDL_RestoreWindow(window->sdl);
      }
    }
  }
  return wasVisible;
}

BOOL UpdateWindow(HWND hwnd) {
  return FromHwnd(hwnd) != nullptr ? TRUE : FALSE;
}

BOOL MoveWindow(HWND hwnd, int x, int y, int width, int height, BOOL) {
  WindowObject* window = FromHwnd(hwnd);
  if (window == nullptr) {
    return FALSE;
  }
  window->rect = RECT{x, y, x + width, y + height};
  if (window->sdl != nullptr) {
    const float density = ClientScale(window->sdl);
    SDL_SetWindowSize(window->sdl, static_cast<int>(width / density), static_cast<int>(height / density));
    SDL_SetWindowPosition(window->sdl, x, y);
    RefreshRect(window);
  }
  return TRUE;
}

BOOL SetWindowPos(HWND hwnd, HWND, int x, int y, int width, int height, UINT flags) {
  WindowObject* window = FromHwnd(hwnd);
  if (window == nullptr) {
    return FALSE;
  }
  const bool noSize = (flags & 0x0001) != 0;  // SWP_NOSIZE
  const bool noMove = (flags & 0x0002) != 0;  // SWP_NOMOVE
  return MoveWindow(hwnd, noMove ? window->rect.left : x, noMove ? window->rect.top : y,
                    noSize ? window->rect.right - window->rect.left : width, noSize ? window->rect.bottom - window->rect.top : height,
                    TRUE);
}

BOOL GetWindowRect(HWND hwnd, LPRECT rect) {
  if (hwnd == TrayHwnd() && rect != nullptr) {
    *rect = RECT{};
    return TRUE;
  }
  WindowObject* window = FromHwnd(hwnd);
  if (window == nullptr || rect == nullptr) {
    return FALSE;
  }
  RefreshRect(window);
  // No decorations are modelled: the window rectangle is the client area.
  *rect = window->rect;
  return TRUE;
}

BOOL GetClientRect(HWND hwnd, LPRECT rect) {
  WindowObject* window = FromHwnd(hwnd);
  if (window == nullptr || rect == nullptr) {
    return FALSE;
  }
  RefreshRect(window);
  *rect = RECT{0, 0, window->rect.right - window->rect.left, window->rect.bottom - window->rect.top};
  return TRUE;
}

BOOL AdjustWindowRect(LPRECT, DWORD, BOOL) {
  // SDL sizes windows by their client area, so no frame is added.
  return TRUE;
}

BOOL ClientToScreen(HWND hwnd, LPPOINT point) {
  WindowObject* window = FromHwnd(hwnd);
  if (window == nullptr || point == nullptr) {
    return FALSE;
  }
  RefreshRect(window);
  point->x += window->rect.left;
  point->y += window->rect.top;
  return TRUE;
}

BOOL ScreenToClient(HWND hwnd, LPPOINT point) {
  WindowObject* window = FromHwnd(hwnd);
  if (window == nullptr || point == nullptr) {
    return FALSE;
  }
  RefreshRect(window);
  point->x -= window->rect.left;
  point->y -= window->rect.top;
  return TRUE;
}

BOOL IsIconic(HWND hwnd) {
  WindowObject* window = FromHwnd(hwnd);
  return window != nullptr && window->sdl != nullptr && (SDL_GetWindowFlags(window->sdl) & SDL_WINDOW_MINIMIZED) != 0 ? TRUE : FALSE;
}

BOOL IsWindowVisible(HWND hwnd) {
  WindowObject* window = FromHwnd(hwnd);
  return window != nullptr && window->visible ? TRUE : FALSE;
}

HWND GetActiveWindow() {
  std::lock_guard lock(g_mutex);
  WindowObject* main = MainWindow();
  if (main == nullptr) {
    return nullptr;
  }
  // Headless windows count as active, so the client keeps running.
  if (main->sdl == nullptr || (SDL_GetWindowFlags(main->sdl) & SDL_WINDOW_INPUT_FOCUS) != 0) {
    return ToHwnd(main);
  }
  return nullptr;
}

HWND SetActiveWindow(HWND hwnd) {
  WindowObject* window = FromHwnd(hwnd);
  if (window != nullptr && window->sdl != nullptr) {
    SDL_RaiseWindow(window->sdl);
  }
  return GetActiveWindow();
}

HWND SetFocus(HWND hwnd) {
  const HWND previous = g_focus;
  g_focus = hwnd;
  return previous;
}

HWND FindWindowA(LPCSTR className, LPCSTR windowName) {
  std::lock_guard lock(g_mutex);
  for (WindowObject* window : Windows()) {
    if (window->destroyed) continue;
    if (className != nullptr && Lower(className) != Lower(window->className)) continue;
    if (windowName != nullptr && window->title != windowName) continue;
    return ToHwnd(window);
  }
  if (className != nullptr && windowName == nullptr && Lower(className) == "shell_traywnd") {
    return TrayHwnd();  // see TrayHwnd
  }
  // Other programs' windows (another client) do not exist here.
  return nullptr;
}

HWND WindowFromPoint(POINT) {
  return GetActiveWindow();
}

HWND GetParent(HWND hwnd) {
  WindowObject* window = FromHwnd(hwnd);
  return window != nullptr ? window->parent : nullptr;
}

HWND SetParent(HWND child, HWND parent) {
  WindowObject* window = FromHwnd(child);
  if (window == nullptr) {
    return nullptr;
  }
  const HWND previous = window->parent;
  window->parent = parent;
  return previous;
}

// GetWindow is not provided: the client never calls it, and SDL's static
// library defines a global function of that name (SDL_x11clipboard.c).

LONG SetWindowLongA(HWND hwnd, int index, LONG value) {
  WindowObject* window = FromHwnd(hwnd);
  if (window == nullptr) {
    return 0;
  }
  if (index == -16) {  // GWL_STYLE
    const LONG previous = static_cast<LONG>(window->style);
    window->style = static_cast<DWORD>(value);
    return previous;
  }
  PORT_TODO("SetWindowLongA index other than GWL_STYLE");
  return 0;
}

int GetWindowTextA(HWND hwnd, LPSTR text, int size) {
  WindowObject* window = FromHwnd(hwnd);
  if (window == nullptr || text == nullptr || size <= 0) {
    return 0;
  }
  lstrcpynA(text, window->title.c_str(), size);
  return lstrlenA(text);
}

BOOL SetWindowTextA(HWND hwnd, LPCSTR text) {
  WindowObject* window = FromHwnd(hwnd);
  if (window == nullptr) {
    return FALSE;
  }
  window->title = text != nullptr ? text : "";
  if (window->sdl != nullptr) {
    SDL_SetWindowTitle(window->sdl, AnsiToUtf8(window->title).c_str());
  }
  return TRUE;
}

BOOL ValidateRect(HWND, const RECT*) {
  return TRUE;
}

// --- messages ---------------------------------------------------------------------------

LRESULT DefWindowProcA(HWND hwnd, UINT message, WPARAM wParam, LPARAM) {
  switch (message) {
    case WM_CLOSE:
      DestroyWindow(hwnd);
      return 0;
    case WM_SYSCOMMAND:
      if ((wParam & 0xFFF0) == SC_CLOSE) {
        PostMessageA(hwnd, WM_CLOSE, 0, 0);
      } else if ((wParam & 0xFFF0) == SC_MINIMIZE) {
        CloseWindow(hwnd);
      }
      return 0;
    case WM_SETCURSOR:
      return TRUE;
    default:
      return 0;
  }
}

LRESULT CallWindowProcA(WNDPROC procedure, HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
  return procedure != nullptr ? procedure(hwnd, message, wParam, lParam) : 0;
}

LRESULT SendMessageA(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
  WindowObject* window = FromHwnd(hwnd);
  if (window == nullptr || window->procedure == nullptr) {
    return 0;
  }
  return window->procedure(hwnd, message, wParam, lParam);
}

BOOL PostMessageA(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
  DWORD thread = CurrentThreadId();
  if (hwnd != nullptr) {
    WindowObject* window = FromHwnd(hwnd);
    if (window == nullptr) {
      SetLastError(1400);
      return FALSE;
    }
    thread = window->thread;
  }
  std::lock_guard lock(g_mutex);
  Post(thread, hwnd, message, wParam, lParam);
  return TRUE;
}

BOOL PostThreadMessageA(DWORD threadId, UINT message, WPARAM wParam, LPARAM lParam) {
  std::lock_guard lock(g_mutex);
  Post(threadId, nullptr, message, wParam, lParam);
  return TRUE;
}

void PostQuitMessage(int code) {
  std::lock_guard lock(g_mutex);
  MessageQueue& queue = Queues()[CurrentThreadId()];
  queue.quit = true;
  queue.quitCode = code;
}

BOOL PeekMessageA(LPMSG message, HWND hwnd, UINT filterMin, UINT filterMax, UINT remove) {
  const DWORD thread = CurrentThreadId();
  if (thread == g_guiThread) {
    PumpSdl();
  }
  std::lock_guard lock(g_mutex);
  MessageQueue& queue = Queues()[thread];
  for (auto it = queue.messages.begin(); it != queue.messages.end(); ++it) {
    if (Matches(*it, hwnd, filterMin, filterMax)) {
      *message = *it;
      if ((remove & PM_REMOVE) != 0) {
        queue.messages.erase(it);
      }
      return TRUE;
    }
  }
  if (thread == g_guiThread && hwnd == nullptr && filterMin == 0 && filterMax == 0) {
    // The client's loop drained the queue and goes on to its frame.
    std::fill(std::begin(g_pressedThisFrame), std::end(g_pressedThisFrame), false);
  }
  if (queue.quit && (filterMin == 0 || (WM_QUIT >= filterMin && WM_QUIT <= filterMax))) {
    *message = MSG{};
    message->message = WM_QUIT;
    message->wParam = static_cast<WPARAM>(queue.quitCode);
    if ((remove & PM_REMOVE) != 0) {
      queue.quit = false;
    }
    return TRUE;
  }
  return FALSE;
}

BOOL TranslateMessage(const MSG* message) {
  // Printable characters arrive as SDL text input (WM_CHAR, see Translate);
  // the control characters Windows derives from key presses are made here.
  if (message == nullptr || message->message != WM_KEYDOWN) {
    return FALSE;
  }
  int character = 0;
  switch (message->wParam) {
    case VK_RETURN: character = '\r'; break;
    case VK_BACK: character = '\b'; break;
    case VK_TAB: character = '\t'; break;
    case VK_ESCAPE: character = 0x1B; break;
    default:
      if ((g_keys[VK_CONTROL] & 0x80) != 0 && message->wParam >= 'A' && message->wParam <= 'Z') {
        character = static_cast<int>(message->wParam - 'A' + 1);  // Ctrl+A = 1, Ctrl+V = 22, ...
      }
      break;
  }
  if (character == 0) {
    return FALSE;
  }
  std::lock_guard lock(g_mutex);
  // Inserted right after the key-down, like Windows' TranslateMessage.
  MessageQueue& queue = Queues()[CurrentThreadId()];
  MSG msg = *message;
  msg.message = WM_CHAR;
  msg.wParam = static_cast<WPARAM>(character);
  queue.messages.push_front(msg);
  return TRUE;
}

LRESULT DispatchMessageA(const MSG* message) {
  if (message == nullptr || message->hwnd == nullptr) {
    return 0;
  }
  return SendMessageA(message->hwnd, message->message, message->wParam, message->lParam);
}

// --- dialogs ----------------------------------------------------------------------------

int MessageBoxA(HWND, LPCSTR text, LPCSTR caption, UINT type) {
  const std::string body = AnsiToUtf8(text != nullptr ? text : "");
  const std::string title = AnsiToUtf8(caption != nullptr ? caption : "");
  PORT_LOG_WARN("MessageBox [%s]: %s", title.c_str(), body.c_str());
  int defaultButton = IDOK;
  switch (type & 0xF) {
    case MB_OKCANCEL:
    case 3:  // MB_YESNOCANCEL
    case 5:  // MB_RETRYCANCEL
      defaultButton = IDCANCEL;
      break;
    case 4:  // MB_YESNO
      defaultButton = IDNO;
      break;
    case 2:  // MB_ABORTRETRYIGNORE
      defaultButton = IDABORT;
      break;
    default:
      break;
  }
  const char* noDialogs = std::getenv("RODECOMP_NO_DIALOGS");
  // A filtered box (CARAVAN_IGNORE_ERRORS) is only logged, as above.
  if ((noDialogs != nullptr && noDialogs[0] == '1') || !g_sdlReady || port::MessageBoxFiltered(text, caption)) {
    return defaultButton;
  }
  std::vector<SDL_MessageBoxButtonData> buttons;
  switch (type & 0xF) {
    case MB_OKCANCEL: buttons = {{0, IDOK, "OK"}, {0, IDCANCEL, "Cancel"}}; break;
    case 3: buttons = {{0, IDYES, "Yes"}, {0, IDNO, "No"}, {0, IDCANCEL, "Cancel"}}; break;
    case 4: buttons = {{0, IDYES, "Yes"}, {0, IDNO, "No"}}; break;
    case 5: buttons = {{0, IDRETRY, "Retry"}, {0, IDCANCEL, "Cancel"}}; break;
    case 2: buttons = {{0, IDABORT, "Abort"}, {0, IDRETRY, "Retry"}, {0, IDIGNORE, "Ignore"}}; break;
    default: buttons = {{0, IDOK, "OK"}}; break;
  }
  buttons.front().flags |= SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT;
  for (auto& button : buttons) {
    if (button.buttonID == defaultButton) {
      button.flags |= SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT;
    }
  }
  const SDL_MessageBoxData data{(type & 0xF0) == 0x10 ? SDL_MESSAGEBOX_ERROR
                                : (type & 0xF0) == 0x30 ? SDL_MESSAGEBOX_WARNING
                                                        : SDL_MESSAGEBOX_INFORMATION,
                                nullptr,
                                title.c_str(),
                                body.c_str(),
                                static_cast<int>(buttons.size()),
                                buttons.data(),
                                nullptr};
  int pressed = defaultButton;
  if (!SDL_ShowMessageBox(&data, &pressed)) {
    return defaultButton;
  }
  return pressed;
}

INT_PTR DialogBoxParamA(HINSTANCE, LPCSTR, HWND, DLGPROC, LPARAM) {
  PORT_TODO("DialogBoxParamA (dialog resources)");
  return IDCANCEL;
}

BOOL EndDialog(HWND, INT_PTR) {
  return TRUE;
}

HWND GetDlgItem(HWND, int) {
  return nullptr;
}

BOOL SetScrollRange(HWND, int, int, int, BOOL) {
  return TRUE;
}

// --- system metrics, rectangles ---------------------------------------------------------

int GetSystemMetrics(int index) {
  if (index == SM_CXSCREEN || index == SM_CYSCREEN) {
    int width = 1920, height = 1080;
    if (g_sdlReady) {
      if (const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay())) {
        const float density = NativePixels() ? mode->pixel_density : 1.0f;
        width = static_cast<int>(mode->w * density);
        height = static_cast<int>(mode->h * density);
      }
    }
    return index == SM_CXSCREEN ? width : height;
  }
  // Frame, caption and border sizes: SDL windows are sized by their client area.
  return 0;
}

BOOL SetRect(LPRECT rect, int left, int top, int right, int bottom) {
  if (rect == nullptr) {
    return FALSE;
  }
  *rect = RECT{left, top, right, bottom};
  return TRUE;
}

BOOL PtInRect(const RECT* rect, POINT point) {
  return rect != nullptr && point.x >= rect->left && point.x < rect->right && point.y >= rect->top && point.y < rect->bottom ? TRUE
                                                                                                                              : FALSE;
}

HMONITOR MonitorFromWindow(HWND, DWORD) {
  static int monitor;
  return reinterpret_cast<HMONITOR>(&monitor);
}

// --- keyboard ---------------------------------------------------------------------------

SHORT GetKeyState(int key) {
  if (key < 0 || key > 255) {
    return 0;
  }
  const BYTE state = g_keys[key];
  return static_cast<SHORT>(((state & 0x80) != 0 ? 0x8000 : 0) | (state & 0x01));
}

SHORT GetAsyncKeyState(int key) {
  if (key < 0 || key > 255) {
    return 0;
  }
  return static_cast<SHORT>((g_keys[key] & 0x80) != 0 ? 0x8000 : 0);
}

HKL GetKeyboardLayout(DWORD) {
  const LANGID language = GetUserDefaultLangID();
  return reinterpret_cast<HKL>(static_cast<std::uintptr_t>(language) | (static_cast<std::uintptr_t>(language) << 16));
}

// --- mouse and cursor -------------------------------------------------------------------

HWND SetCapture(HWND hwnd) {
  const HWND previous = g_capture;
  g_capture = hwnd;
  if (g_sdlReady) {
    SDL_CaptureMouse(true);
  }
  return previous;
}

BOOL ReleaseCapture() {
  g_capture = nullptr;
  if (g_sdlReady) {
    SDL_CaptureMouse(false);
  }
  return TRUE;
}

BOOL GetCursorPos(LPPOINT point) {
  if (point == nullptr) {
    return FALSE;
  }
  std::lock_guard lock(g_mutex);
  WindowObject* main = MainWindow();
  const POINT origin = main != nullptr ? POINT{main->rect.left, main->rect.top} : POINT{0, 0};
  *point = POINT{origin.x + g_mouse.x, origin.y + g_mouse.y};
  return TRUE;
}

BOOL SetCursorPos(int x, int y) {
  std::lock_guard lock(g_mutex);
  WindowObject* main = MainWindow();
  if (main == nullptr) {
    return FALSE;
  }
  g_mouse = POINT{x - main->rect.left, y - main->rect.top};
  if (main->sdl != nullptr) {
    const float density = ClientScale(main->sdl);
    SDL_WarpMouseInWindow(main->sdl, static_cast<float>(g_mouse.x) / density, static_cast<float>(g_mouse.y) / density);
  }
  return TRUE;
}

HCURSOR SetCursor(HCURSOR cursor) {
  const HCURSOR previous = g_cursor;
  if (cursor != previous) {
    g_cursor = cursor;
    ApplyCursor();
  }
  return previous;
}

int ShowCursor(BOOL show) {
  g_cursorCount += show ? 1 : -1;
  ApplyCursor();
  return g_cursorCount;
}

BOOL ClipCursor(const RECT* rect) {
  std::lock_guard lock(g_mutex);
  WindowObject* main = MainWindow();
  if (main == nullptr || main->sdl == nullptr) {
    return TRUE;
  }
  if (rect == nullptr) {
    SDL_SetWindowMouseRect(main->sdl, nullptr);
    return TRUE;
  }
  // ClipCursor takes screen coordinates; SDL wants window coordinates (points).
  const float density = ClientScale(main->sdl);
  const SDL_Rect area{static_cast<int>((rect->left - main->rect.left) / density), static_cast<int>((rect->top - main->rect.top) / density),
                      static_cast<int>((rect->right - rect->left) / density), static_cast<int>((rect->bottom - rect->top) / density)};
  SDL_SetWindowMouseRect(main->sdl, &area);
  return TRUE;
}

HCURSOR LoadCursorA(HINSTANCE, LPCSTR) {
  // The client draws its own cursor; the system one is SDL's default arrow.
  return reinterpret_cast<HCURSOR>(&g_arrowCursor);
}

HICON LoadIconA(HINSTANCE, LPCSTR) {
  static int icon;
  return reinterpret_cast<HICON>(&icon);
}

HBITMAP LoadBitmapA(HINSTANCE, LPCSTR) {
  PORT_TODO("LoadBitmapA (bitmap resources)");
  return nullptr;
}

BOOL DrawIcon(HDC, int, int, HICON) {
  return TRUE;
}

// --- clipboard --------------------------------------------------------------------------

BOOL OpenClipboard(HWND) {
  return TRUE;
}

BOOL CloseClipboard() {
  return TRUE;
}

BOOL EmptyClipboard() {
  ClipboardText().clear();
  return TRUE;
}

HANDLE GetClipboardData(UINT format) {
  if (format != CF_TEXT) {
    return nullptr;
  }
  std::string text = ClipboardText();
  if (g_sdlReady && SDL_HasClipboardText()) {
    char* utf8 = SDL_GetClipboardText();
    text = Utf8ToClientText(utf8 != nullptr ? utf8 : "");
    SDL_free(utf8);
  }
  // The returned block belongs to the clipboard, which frees the previous one.
  if (g_clipboardData != nullptr) {
    GlobalFree(g_clipboardData);
  }
  g_clipboardData = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1);
  if (g_clipboardData != nullptr) {
    std::memcpy(g_clipboardData, text.c_str(), text.size() + 1);
  }
  return g_clipboardData;
}

HANDLE SetClipboardData(UINT format, HANDLE data) {
  if (format != CF_TEXT || data == nullptr) {
    return nullptr;
  }
  ClipboardText() = static_cast<const char*>(data);
  if (g_sdlReady) {
    SDL_SetClipboardText(ClientTextToUtf8(ClipboardText()).c_str());
  }
  // The clipboard now owns the block.
  GlobalFree(data);
  return data;
}

}  // extern "C"
