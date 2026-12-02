// Scripted input for unattended runs (screenshots of screens behind dialogs):
//
//   RODECOMP_INPUT_SCRIPT="200:click 585 584;260:key 13;300:text hello"
//
// Each entry fires once when that frame is presented:
//   click X Y   moves the cursor to client coordinates (X, Y) and presses the
//               left button; it is released two frames later (the client
//               samples buttons once per frame, see Client/Input/Mouse.cpp)
//   key VK      WM_KEYDOWN, then WM_KEYUP one frame later (VK in decimal)
//   text ABC    one WM_CHAR per byte
// The client reads the mouse position with GetCursorPos, so `click` moves the
// real cursor on Windows. Debugging aid only; nothing runs without the
// variable.
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

#include "platform/Log.h"
#include "render/d3d9/D3D9Objects.h"

namespace port::d3d9vk {

namespace {

struct Step {
  std::uint64_t frame;
  UINT message;
  WPARAM wParam;
  POINT client;  // click position (WM_MOUSEMOVE / button messages)
};

std::vector<Step> Parse(const char* script) {
  std::vector<Step> steps;
  std::stringstream entries(script);
  std::string entry;
  while (std::getline(entries, entry, ';')) {
    const std::size_t colon = entry.find(':');
    if (colon == std::string::npos) continue;
    const std::uint64_t frame = std::strtoull(entry.c_str(), nullptr, 10);
    std::stringstream action(entry.substr(colon + 1));
    std::string verb;
    action >> verb;
    if (verb == "click") {
      POINT point{};
      action >> point.x >> point.y;
      steps.push_back({frame, WM_MOUSEMOVE, 0, point});
      steps.push_back({frame, WM_LBUTTONDOWN, 0x0001 /* MK_LBUTTON */, point});
      steps.push_back({frame + 2, WM_LBUTTONUP, 0, point});
    } else if (verb == "key") {
      unsigned key = 0;
      action >> key;
      steps.push_back({frame, WM_KEYDOWN, key, {}});
      steps.push_back({frame + 1, WM_KEYUP, key, {}});
    } else if (verb == "text") {
      std::string text;
      std::getline(action >> std::ws, text);
      for (unsigned char c : text) {
        steps.push_back({frame, WM_CHAR, c, {}});
      }
    } else {
      PORT_LOG_WARN("RODECOMP_INPUT_SCRIPT: unknown action '%s'", verb.c_str());
    }
  }
  return steps;
}

}  // namespace

void RunInputScript(HWND window, std::uint64_t frame) {
  static const std::vector<Step> steps = [] {
    const char* script = std::getenv("RODECOMP_INPUT_SCRIPT");
    return script != nullptr ? Parse(script) : std::vector<Step>{};
  }();
  for (const Step& step : steps) {
    if (step.frame != frame) continue;
    LPARAM lParam = 0;
    if (step.message == WM_MOUSEMOVE || step.message == WM_LBUTTONDOWN || step.message == WM_LBUTTONUP) {
      POINT screen = step.client;
      ClientToScreen(window, &screen);
      SetCursorPos(screen.x, screen.y);
      lParam = MAKELPARAM(step.client.x, step.client.y);
    } else if (step.message == WM_KEYDOWN || step.message == WM_KEYUP) {
      lParam = step.message == WM_KEYUP ? static_cast<LPARAM>(0xC0000001u) : 1;
    }
    PostMessageA(window, step.message, step.wParam, lParam);
  }
}

}  // namespace port::d3d9vk
