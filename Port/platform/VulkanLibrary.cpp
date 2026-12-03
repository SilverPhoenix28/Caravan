#include "platform/VulkanLibrary.h"

#if defined(__APPLE__)
#include <dlfcn.h>

#include <SDL3/SDL_hints.h>

#include "platform/Log.h"
#endif

namespace port {

#if defined(__APPLE__)
namespace {

const char* FindVulkanLibrary() {
  if (const char* chosen = SDL_GetHint(SDL_HINT_VULKAN_LIBRARY); chosen != nullptr && chosen[0] != '\0') {
    return chosen;
  }
  // The Khronos loader first (it supports layers, e.g. validation), then
  // MoltenVK directly. App bundle first, then the usual install locations.
  static const char* const kCandidates[] = {
      "@executable_path/../Frameworks/libvulkan.1.dylib",
      "@executable_path/../Frameworks/libMoltenVK.dylib",
      "libvulkan.1.dylib",
      "/usr/local/lib/libvulkan.1.dylib",
      "/usr/local/opt/vulkan-loader/lib/libvulkan.1.dylib",  // Homebrew on Intel
      "/opt/homebrew/lib/libvulkan.1.dylib",
      "/opt/homebrew/opt/vulkan-loader/lib/libvulkan.1.dylib",
      "libMoltenVK.dylib",
      "/usr/local/lib/libMoltenVK.dylib",
      "/usr/local/opt/molten-vk/lib/libMoltenVK.dylib",  // Homebrew on Intel
      "/opt/homebrew/lib/libMoltenVK.dylib",
      "/opt/homebrew/opt/molten-vk/lib/libMoltenVK.dylib",
  };
  for (const char* candidate : kCandidates) {
    // Kept open: SDL and volk open the same library again (reference counted).
    if (dlopen(candidate, RTLD_NOW | RTLD_LOCAL) != nullptr) {
      SDL_SetHint(SDL_HINT_VULKAN_LIBRARY, candidate);
      return candidate;
    }
  }
  PORT_LOG_WARN("No Vulkan library found (install the Vulkan SDK, or `brew install molten-vk vulkan-loader`)");
  return nullptr;
}

}  // namespace

const char* VulkanLibraryPath() {
  static const char* const path = FindVulkanLibrary();
  return path;
}
#else
const char* VulkanLibraryPath() {
  return nullptr;
}
#endif

}  // namespace port
