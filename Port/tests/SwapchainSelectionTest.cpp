// Swapchain format / present mode / extent selection. Pure logic, no GPU needed.
#include <vector>

#include "render/vulkan/Swapchain.h"
#include "tests/TestMain.h"

using port::vk::ChooseExtent;
using port::vk::ChoosePresentMode;
using port::vk::ChooseSurfaceFormat;
using port::vk::PresentModePreference;

static void PresentModes() {
  const std::vector<VkPresentModeKHR> fifoOnly = {VK_PRESENT_MODE_FIFO_KHR};
  const std::vector<VkPresentModeKHR> all = {VK_PRESENT_MODE_FIFO_KHR, VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR};
  const std::vector<VkPresentModeKHR> noMailbox = {VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_FIFO_KHR};
  const std::vector<VkPresentModeKHR> noImmediate = {VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_FIFO_KHR};

  PORT_CHECK(ChoosePresentMode(all, PresentModePreference::Fifo) == VK_PRESENT_MODE_FIFO_KHR);
  PORT_CHECK(ChoosePresentMode(all, PresentModePreference::Mailbox) == VK_PRESENT_MODE_MAILBOX_KHR);
  PORT_CHECK(ChoosePresentMode(all, PresentModePreference::Immediate) == VK_PRESENT_MODE_IMMEDIATE_KHR);
  PORT_CHECK(ChoosePresentMode(fifoOnly, PresentModePreference::Mailbox) == VK_PRESENT_MODE_FIFO_KHR);
  PORT_CHECK(ChoosePresentMode(fifoOnly, PresentModePreference::Immediate) == VK_PRESENT_MODE_FIFO_KHR);
  PORT_CHECK(ChoosePresentMode(noMailbox, PresentModePreference::Mailbox) == VK_PRESENT_MODE_IMMEDIATE_KHR);
  PORT_CHECK(ChoosePresentMode(noImmediate, PresentModePreference::Immediate) == VK_PRESENT_MODE_MAILBOX_KHR);
}

static void SurfaceFormats() {
  const std::vector<VkSurfaceFormatKHR> typical = {
      {VK_FORMAT_B8G8R8A8_SRGB, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR},
      {VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR},
  };
  PORT_CHECK(ChooseSurfaceFormat(typical).format == VK_FORMAT_B8G8R8A8_UNORM);

  const std::vector<VkSurfaceFormatKHR> rgbaOnly = {
      {VK_FORMAT_R8G8B8A8_SRGB, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR},
      {VK_FORMAT_R8G8B8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR},
  };
  PORT_CHECK(ChooseSurfaceFormat(rgbaOnly).format == VK_FORMAT_R8G8B8A8_UNORM);

  const std::vector<VkSurfaceFormatKHR> undefined = {{VK_FORMAT_UNDEFINED, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR}};
  PORT_CHECK(ChooseSurfaceFormat(undefined).format == VK_FORMAT_B8G8R8A8_UNORM);

  const std::vector<VkSurfaceFormatKHR> unusual = {{VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR}};
  PORT_CHECK(ChooseSurfaceFormat(unusual).format == VK_FORMAT_A2B10G10R10_UNORM_PACK32);
}

static void Extents() {
  VkSurfaceCapabilitiesKHR fixed{};
  fixed.currentExtent = {800, 600};
  PORT_CHECK(ChooseExtent(fixed, {1024, 768}).width == 800);

  VkSurfaceCapabilitiesKHR flexible{};
  flexible.currentExtent = {UINT32_MAX, UINT32_MAX};
  flexible.minImageExtent = {1, 1};
  flexible.maxImageExtent = {4096, 2048};
  const VkExtent2D clamped = ChooseExtent(flexible, {8192, 768});
  PORT_CHECK(clamped.width == 4096 && clamped.height == 768);

  // Minimised: a zero size stays zero so the caller skips the recreate.
  VkSurfaceCapabilitiesKHR minimised{};
  minimised.currentExtent = {0, 0};
  PORT_CHECK(ChooseExtent(minimised, {1024, 768}).width == 0);
}

int main() {
  PresentModes();
  SurfaceFormats();
  Extents();
  return port::test::Finish();
}
