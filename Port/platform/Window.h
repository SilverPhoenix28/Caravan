// SDL3 window that owns SDL's video subsystem.
//
// Phase 1 only needs creation, the event pump and Vulkan surface creation.
// Phase 3/4 will translate SDL events into the client's WndProc messages
// (Client/Application/ApplicationMessages.cpp).
#pragma once

#include <cstdint>
#include <vector>

#include <volk.h>

struct SDL_Window;

namespace port {

// What happened during one PumpEvents() call.
struct WindowEvents {
  bool quitRequested = false;
  // The drawable size changed (resize, DPI change, fullscreen toggle).
  bool resized = false;
};

struct WindowConfig {
  const char* title = "Ragnarok";
  int width = 1024;
  int height = 768;
  bool fullscreen = false;
  bool resizable = true;
};

class Window {
 public:
  explicit Window(const WindowConfig& config);
  ~Window();

  Window(const Window&) = delete;
  Window& operator=(const Window&) = delete;

  SDL_Window* Handle() const { return window_; }

  // Drains the SDL event queue. Alt+Enter toggles borderless fullscreen.
  WindowEvents PumpEvents();

  bool IsMinimized() const;
  // Size of the drawable area in pixels (not points), which is what the
  // swapchain must match on high-DPI displays.
  void PixelSize(std::uint32_t& width, std::uint32_t& height) const;
  void ToggleFullscreen();

  // Instance extensions SDL needs to create a surface for this window.
  static std::vector<const char*> RequiredVulkanInstanceExtensions();
  // vkGetInstanceProcAddr of the Vulkan loader SDL opened, so that volk and SDL
  // use the same loader.
  static PFN_vkGetInstanceProcAddr VulkanLoader();

  // The caller owns the returned surface (vkDestroySurfaceKHR before the instance).
  VkSurfaceKHR CreateVulkanSurface(VkInstance instance) const;

 private:
  SDL_Window* window_ = nullptr;
};

}  // namespace port
