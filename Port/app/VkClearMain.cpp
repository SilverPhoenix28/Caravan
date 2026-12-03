// port_vkclear: the phase-1 Vulkan smoke test, kept as a standalone tool.
//
// Opens an SDL3 window and clears it to a colour through Vulkan: checks the
// driver, swapchain handling and validation independently of the client.
// The client itself is `caravan` (ClientMain.cpp).
//
// Options:
//   --frames N         render N frames, then exit (smoke tests / CI)
//   --vsync MODE       fifo (default), mailbox or immediate
//   --fullscreen       start in borderless fullscreen (Alt+Enter toggles)
//   --validation       same as RODECOMP_VK_VALIDATION=1
//   --device N         use GPU N (see the log), same as RODECOMP_VK_DEVICE=N
//
// Exit codes: 0 ok, 1 validation errors were reported, 2 startup failure,
// 3 bad command line.
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_messagebox.h>
#include <SDL3/SDL_timer.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <optional>
#include <string_view>

#include "platform/Log.h"
#include "platform/Window.h"
#include "render/vulkan/FrameLoop.h"
#include "render/vulkan/Swapchain.h"
#include "render/vulkan/VkCommon.h"
#include "render/vulkan/VulkanDevice.h"
#include "render/vulkan/VulkanInstance.h"

namespace {

struct Options {
  std::optional<std::uint64_t> frameLimit;
  port::vk::PresentModePreference presentMode = port::vk::PresentModePreference::Fifo;
  bool fullscreen = false;
  bool validation = false;
  std::optional<std::uint32_t> device;
};

bool ParseOptions(int argc, char** argv, Options& options) {
  for (int index = 1; index < argc; ++index) {
    const std::string_view argument = argv[index];
    const bool hasValue = index + 1 < argc;
    if (argument == "--frames" && hasValue) {
      options.frameLimit = std::strtoull(argv[++index], nullptr, 10);
    } else if (argument == "--vsync" && hasValue) {
      const std::string_view mode = argv[++index];
      if (mode == "fifo") {
        options.presentMode = port::vk::PresentModePreference::Fifo;
      } else if (mode == "mailbox") {
        options.presentMode = port::vk::PresentModePreference::Mailbox;
      } else if (mode == "immediate") {
        options.presentMode = port::vk::PresentModePreference::Immediate;
      } else {
        PORT_LOG_ERROR("Unknown --vsync mode '%s'", argv[index]);
        return false;
      }
    } else if (argument == "--fullscreen") {
      options.fullscreen = true;
    } else if (argument == "--validation") {
      options.validation = true;
    } else if (argument == "--device" && hasValue) {
      options.device = static_cast<std::uint32_t>(std::strtoul(argv[++index], nullptr, 10));
    } else {
      PORT_LOG_ERROR("Unknown or incomplete option '%s'", argv[index]);
      return false;
    }
  }
  return true;
}

// Destroys the surface after everything that uses it and before the instance.
class SurfaceOwner {
 public:
  SurfaceOwner(VkInstance instance, VkSurfaceKHR surface) : instance_(instance), surface_(surface) {}
  ~SurfaceOwner() { vkDestroySurfaceKHR(instance_, surface_, nullptr); }
  SurfaceOwner(const SurfaceOwner&) = delete;
  SurfaceOwner& operator=(const SurfaceOwner&) = delete;
  VkSurfaceKHR Handle() const { return surface_; }

 private:
  VkInstance instance_;
  VkSurfaceKHR surface_;
};

int Run(const Options& options) {
  port::WindowConfig windowConfig;
  windowConfig.fullscreen = options.fullscreen;
  port::Window window(windowConfig);

  port::vk::InstanceConfig instanceConfig;
  instanceConfig.applicationName = "Ragnarok";
  instanceConfig.requiredExtensions = port::Window::RequiredVulkanInstanceExtensions();
  instanceConfig.validation = options.validation || port::vk::ValidationRequestedByEnvironment();
  instanceConfig.loader = port::Window::VulkanLoader();

  std::uint32_t validationErrors = 0;
  {
    port::vk::VulkanInstance instance(instanceConfig);
    {
      SurfaceOwner surface(instance.Handle(), window.CreateVulkanSurface(instance.Handle()));
      port::vk::VulkanDevice device(instance, surface.Handle(), options.device);
      port::vk::Swapchain swapchain(device, surface.Handle());
      port::vk::FrameLoop frames(device, swapchain);

      // Dark slate blue: easy to tell apart from an uninitialised (black) or
      // garbage back buffer.
      const float clearColor[4] = {0.10f, 0.16f, 0.28f, 1.0f};
      bool swapchainStale = true;

      for (;;) {
        const port::WindowEvents events = window.PumpEvents();
        if (events.quitRequested) {
          break;
        }
        if (options.frameLimit && frames.FrameNumber() >= *options.frameLimit) {
          break;
        }
        swapchainStale = swapchainStale || events.resized;

        if (window.IsMinimized()) {
          SDL_Delay(16);
          continue;
        }

        if (swapchainStale) {
          std::uint32_t width = 0;
          std::uint32_t height = 0;
          window.PixelSize(width, height);
          frames.WaitIdle();
          if (!swapchain.Recreate({width, height}, options.presentMode)) {
            SDL_Delay(16);
            continue;
          }
          swapchainStale = false;
        }

        const port::vk::FrameLoop::Status status = frames.DrawClearFrame(clearColor);
        if (status == port::vk::FrameLoop::Status::SwapchainOutOfDate) {
          swapchainStale = true;
        }
      }

      PORT_LOG_INFO("Rendered %llu frame(s)", static_cast<unsigned long long>(frames.FrameNumber()));
    }
    validationErrors = instance.ValidationErrorCount();
  }

  if (validationErrors != 0) {
    PORT_LOG_ERROR("%u Vulkan validation error(s) were reported", validationErrors);
    return 1;
  }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  Options options;
  if (!ParseOptions(argc, argv, options)) {
    return 3;
  }

  try {
    return Run(options);
  } catch (const std::exception& error) {
    PORT_LOG_ERROR("Startup failed: %s", error.what());
    // Interactive runs get a dialog; scripted runs (--frames) must not block.
    if (!options.frameLimit) {
      SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Ragnarok", error.what(), nullptr);
    }
    return 2;
  }
}
