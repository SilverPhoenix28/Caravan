// Which Vulkan library the port loads, so SDL (window surfaces) and volk
// (everything else) use the same one.
//
// Windows and Linux: the system loader (vulkan-1.dll / libvulkan.so.1) is
// found by name, as SDL and volk already do; nothing to choose.
//
// macOS: there is no system Vulkan. The loader (Vulkan SDK, Homebrew
// vulkan-loader) or MoltenVK itself (Homebrew molten-vk) lives in
// /usr/local/lib or /opt/homebrew/lib, which dlopen() no longer searches for
// bare names on current macOS. SDL then fails with "Failed to load Vulkan
// Portability library" while volk, which hard-codes /usr/local/lib, finds a
// loader: two different libraries for one instance. The lookup below picks
// one path for both.
#pragma once

namespace port {

// The library to load, or nullptr to let SDL and volk search as usual
// (always nullptr outside macOS). The first call also sets SDL's
// SDL_HINT_VULKAN_LIBRARY unless the user set it (SDL_VULKAN_LIBRARY in the
// environment wins, and is then returned too).
const char* VulkanLibraryPath();

}  // namespace port
