// Frame pacing: frames in flight, acquire/submit/present, and the reaction to
// an out-of-date swapchain.
//
// Used by port_vkclear (the phase 1 demo), which only clears the back buffer.
// The client's frames go through render/d3d9/VkBackend, which has its own
// command stream.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include <volk.h>

namespace port::vk {

class Swapchain;
class VulkanDevice;

class FrameLoop {
 public:
  // Two frames in flight: the CPU records frame N+1 while the GPU draws frame N.
  static constexpr std::uint32_t kFramesInFlight = 2;

  enum class Status {
    // The frame was submitted and presented.
    Presented,
    // Nothing was drawn (no swapchain, e.g. a minimised window).
    Skipped,
    // The swapchain must be recreated (the frame may or may not have been shown).
    SwapchainOutOfDate,
  };

  FrameLoop(const VulkanDevice& device, Swapchain& swapchain);
  ~FrameLoop();

  FrameLoop(const FrameLoop&) = delete;
  FrameLoop& operator=(const FrameLoop&) = delete;

  // Acquires an image, clears it to `rgba` and presents it.
  Status DrawClearFrame(const float rgba[4]);

  // Waits for every frame in flight; call before recreating the swapchain.
  void WaitIdle();

  std::uint64_t FrameNumber() const { return frameNumber_; }

 private:
  struct Frame {
    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    VkFence inFlight = VK_NULL_HANDLE;
    VkSemaphore imageAcquired = VK_NULL_HANDLE;
  };

  // Rebuilds what depends on the swapchain (render pass, framebuffers, the
  // per-image semaphores) after a Recreate().
  void SyncWithSwapchain();
  void DestroySwapchainResources();

  const VulkanDevice& device_;
  Swapchain& swapchain_;
  std::uint64_t swapchainGeneration_ = 0;

  std::array<Frame, kFramesInFlight> frames_{};
  std::uint32_t frameIndex_ = 0;
  std::uint64_t frameNumber_ = 0;

  VkRenderPass renderPass_ = VK_NULL_HANDLE;
  VkFormat renderPassFormat_ = VK_FORMAT_UNDEFINED;
  std::vector<VkFramebuffer> framebuffers_;
  // One per swapchain image: the presentation engine may still read the
  // semaphore after our fence signalled, so it can only be reused once the same
  // image is acquired again.
  std::vector<VkSemaphore> renderFinished_;
};

}  // namespace port::vk
