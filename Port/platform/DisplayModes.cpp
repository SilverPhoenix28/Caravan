#include "platform/DisplayModes.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <SDL3/SDL.h>
#endif

#include "platform/Log.h"

namespace port {

#if defined(_WIN32)

std::vector<DisplaySize> EnumerateDisplaySizes() {
  std::vector<DisplaySize> sizes;
  DEVMODEA mode{};
  mode.dmSize = sizeof(mode);
  for (DWORD index = 0; EnumDisplaySettingsA(nullptr, index, &mode); ++index) {
    if (mode.dmBitsPerPel == 32) {
      sizes.push_back({mode.dmPelsWidth, mode.dmPelsHeight});
    }
  }
  return sizes;
}

#else

std::vector<DisplaySize> EnumerateDisplaySizes() {
  std::vector<DisplaySize> sizes;
  if (!SDL_WasInit(SDL_INIT_VIDEO) && !SDL_InitSubSystem(SDL_INIT_VIDEO)) {
    PORT_LOG_WARN("Display modes: SDL video init failed: %s", SDL_GetError());
    return sizes;
  }
  const SDL_DisplayID display = SDL_GetPrimaryDisplay();
  int count = 0;
  SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(display, &count);
  if (modes != nullptr) {
    for (int index = 0; index < count; ++index) {
      sizes.push_back({static_cast<unsigned>(modes[index]->w), static_cast<unsigned>(modes[index]->h)});
    }
    SDL_free(modes);
  }
  if (sizes.empty()) {
    // Headless or a compositor without mode switching: offer the desktop size.
    if (const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(display)) {
      sizes.push_back({static_cast<unsigned>(desktop->w), static_cast<unsigned>(desktop->h)});
    }
  }
  return sizes;
}

#endif

}  // namespace port
