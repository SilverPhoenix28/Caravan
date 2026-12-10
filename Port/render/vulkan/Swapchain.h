// VkSwapchainKHR plus its image views, rebuilt on resize / out-of-date.
//
// D3D9's "device lost / Reset()" maps onto swapchain recreation: the renderer
// calls Recreate() when acquire/present report VK_ERROR_OUT_OF_DATE_KHR or
// VK_SUBOPTIMAL_KHR, or when the window's pixel size changed.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include <volk.h>

namespace port::vk {

class VulkanDevice;

// VSync preference, as stored in the config later (FIFO / MAILBOX / IMMEDIATE).
enum class PresentModePreference { Fifo, Mailbox, Immediate };

// Picks the swapchain format. The fixed-function D3D9 pipeline blends in gamma
// space, so a UNORM (not SRGB) format keeps blending identical to the original.
VkSurfaceFormatKHR ChooseSurfaceFormat(std::span<const VkSurfaceFormatKHR> available);

// FIFO is always available and is the fallback; MAILBOX and IMMEDIATE fall back
// to each other before falling back to FIFO.
VkPresentModeKHR ChoosePresentMode(std::span<const VkPresentModeKHR> available, PresentModePreference preference);

// The present mode the D3D9 device asks for: FIFO when the client wants vsync
// (it leaves D3DPRESENT_INTERVAL_DEFAULT), IMMEDIATE otherwise, unless
// SetPresentModeOverride chose one (CARAVAN_VSYNC: at startup, and again by
// the /vsync chat command while the game runs).
PresentModePreference PresentModeFor(bool vsync);
void SetPresentModeOverride(PresentModePreference preference);
// Changes with every SetPresentModeOverride; the renderer compares it with
// the value its swapchain was built for and rebuilds the swapchain when they
// differ, so an override set in game takes effect at the next present.
std::uint32_t PresentModeGeneration();

// Clamps the window's pixel size to the surface limits.
VkExtent2D ChooseExtent(const VkSurfaceCapabilitiesKHR& capabilities, VkExtent2D desired);

class Swapchain {
 public:
  Swapchain(const VulkanDevice& device, VkSurfaceKHR surface);
  ~Swapchain();

  Swapchain(const Swapchain&) = delete;
  Swapchain& operator=(const Swapchain&) = delete;

  // (Re)creates the swapchain. The caller must make sure the GPU no longer uses
  // the old images (the renderer waits for its fences first). Returns false
  // when the surface has a zero size (minimised window) and nothing was created.
  bool Recreate(VkExtent2D desiredExtent, PresentModePreference presentMode);

  bool IsValid() const { return swapchain_ != VK_NULL_HANDLE; }
  VkSwapchainKHR Handle() const { return swapchain_; }
  VkFormat Format() const { return format_.format; }
  VkExtent2D Extent() const { return extent_; }
  VkPresentModeKHR PresentMode() const { return presentMode_; }
  std::uint32_t ImageCount() const { return static_cast<std::uint32_t>(images_.size()); }
  VkImage Image(std::uint32_t index) const { return images_[index]; }
  VkImageView ImageView(std::uint32_t index) const { return views_[index]; }
  // Incremented on every successful Recreate(), so dependants can notice.
  std::uint64_t Generation() const { return generation_; }

 private:
  void DestroyViews();

  const VulkanDevice& device_;
  VkSurfaceKHR surface_;
  VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
  VkSurfaceFormatKHR format_{};
  VkExtent2D extent_{};
  VkPresentModeKHR presentMode_ = VK_PRESENT_MODE_FIFO_KHR;
  std::vector<VkImage> images_;
  std::vector<VkImageView> views_;
  std::uint64_t generation_ = 0;
};

}  // namespace port::vk
