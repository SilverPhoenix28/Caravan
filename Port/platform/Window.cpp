#include "platform/Window.h"

// volk.h (via Window.h) must come before SDL_vulkan.h so SDL sees the real
// Vulkan handle types instead of declaring its own.
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <stdexcept>
#include <string>

#include "platform/Log.h"
#include "platform/VulkanLibrary.h"

namespace port {
namespace {

[[noreturn]] void ThrowSdlError(const char* what) {
  throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
}

}  // namespace

Window::Window(const WindowConfig& config) {
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
    ThrowSdlError("SDL_InitSubSystem(VIDEO)");
  }

  VulkanLibraryPath();  // macOS: tells SDL which Vulkan library to load
  SDL_WindowFlags flags = SDL_WINDOW_VULKAN;
  if (config.resizable) {
    flags |= SDL_WINDOW_RESIZABLE;
  }
  if (config.fullscreen) {
    flags |= SDL_WINDOW_FULLSCREEN;
  }

  window_ = SDL_CreateWindow(config.title, config.width, config.height, flags);
  if (window_ == nullptr) {
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    ThrowSdlError("SDL_CreateWindow");
  }

  PORT_LOG_INFO("SDL %d.%d.%d, video driver '%s'", SDL_VERSIONNUM_MAJOR(SDL_GetVersion()),
                SDL_VERSIONNUM_MINOR(SDL_GetVersion()), SDL_VERSIONNUM_MICRO(SDL_GetVersion()),
                SDL_GetCurrentVideoDriver());
}

Window::~Window() {
  if (window_ != nullptr) {
    SDL_DestroyWindow(window_);
  }
  SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

WindowEvents Window::PumpEvents() {
  WindowEvents events;
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    switch (event.type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
      events.quitRequested = true;
      break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_RESTORED:
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
    case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
      events.resized = true;
      break;
    case SDL_EVENT_KEY_DOWN:
      if (event.key.key == SDLK_RETURN && (event.key.mod & SDL_KMOD_ALT) != 0 && !event.key.repeat) {
        ToggleFullscreen();
      }
      break;
    default:
      break;
    }
  }
  return events;
}

bool Window::IsMinimized() const {
  return (SDL_GetWindowFlags(window_) & SDL_WINDOW_MINIMIZED) != 0;
}

void Window::PixelSize(std::uint32_t& width, std::uint32_t& height) const {
  int w = 0;
  int h = 0;
  if (!SDL_GetWindowSizeInPixels(window_, &w, &h)) {
    w = 0;
    h = 0;
  }
  width = static_cast<std::uint32_t>(w > 0 ? w : 0);
  height = static_cast<std::uint32_t>(h > 0 ? h : 0);
}

void Window::ToggleFullscreen() {
  const bool fullscreen = (SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) != 0;
  // A null display mode selects borderless "desktop" fullscreen. Exclusive
  // modes come with the options work in phase 8.
  SDL_SetWindowFullscreenMode(window_, nullptr);
  if (!SDL_SetWindowFullscreen(window_, !fullscreen)) {
    PORT_LOG_WARN("SDL_SetWindowFullscreen failed: %s", SDL_GetError());
  }
}

std::vector<const char*> Window::RequiredVulkanInstanceExtensions() {
  Uint32 count = 0;
  const char* const* names = SDL_Vulkan_GetInstanceExtensions(&count);
  if (names == nullptr) {
    ThrowSdlError("SDL_Vulkan_GetInstanceExtensions");
  }
  return std::vector<const char*>(names, names + count);
}

PFN_vkGetInstanceProcAddr Window::VulkanLoader() {
  return reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
}

VkSurfaceKHR Window::CreateVulkanSurface(VkInstance instance) const {
  VkSurfaceKHR surface = VK_NULL_HANDLE;
  if (!SDL_Vulkan_CreateSurface(window_, instance, nullptr, &surface)) {
    ThrowSdlError("SDL_Vulkan_CreateSurface");
  }
  return surface;
}

}  // namespace port
