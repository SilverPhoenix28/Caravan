#include "render/vulkan/Swapchain.h"

#include <algorithm>
#include <atomic>

#include "platform/Log.h"
#include "render/vulkan/VkCommon.h"
#include "render/vulkan/VulkanDevice.h"

namespace port::vk {
namespace {

const char* PresentModeName(VkPresentModeKHR mode) {
  switch (mode) {
  case VK_PRESENT_MODE_IMMEDIATE_KHR:
    return "IMMEDIATE";
  case VK_PRESENT_MODE_MAILBOX_KHR:
    return "MAILBOX";
  case VK_PRESENT_MODE_FIFO_KHR:
    return "FIFO";
  case VK_PRESENT_MODE_FIFO_RELAXED_KHR:
    return "FIFO_RELAXED";
  default:
    return "other";
  }
}

bool Contains(std::span<const VkPresentModeKHR> modes, VkPresentModeKHR mode) {
  return std::find(modes.begin(), modes.end(), mode) != modes.end();
}

}  // namespace

VkSurfaceFormatKHR ChooseSurfaceFormat(std::span<const VkSurfaceFormatKHR> available) {
  // B8G8R8A8 is the D3DFMT_A8R8G8B8 / X8R8G8B8 back buffer layout; R8G8B8A8 is
  // the usual alternative (some Linux drivers, MoltenVK).
  for (VkFormat wanted : {VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM}) {
    for (const VkSurfaceFormatKHR& format : available) {
      if (format.format == wanted && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
        return format;
      }
    }
  }
  if (available.size() == 1 && available[0].format == VK_FORMAT_UNDEFINED) {
    // Old drivers: "anything goes".
    return {VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
  }
  return available.empty() ? VkSurfaceFormatKHR{VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR} : available[0];
}

namespace {

// -1: no override. Written at startup and by /vsync (CARAVAN_VSYNC), read
// when a swapchain is built.
std::atomic<int> g_presentModeOverride{-1};
// Bumped by every SetPresentModeOverride, so a live swapchain notices.
std::atomic<std::uint32_t> g_presentModeGeneration{0};

}  // namespace

PresentModePreference PresentModeFor(bool vsync) {
  const int preference = g_presentModeOverride.load(std::memory_order_relaxed);
  if (preference >= 0) {
    return static_cast<PresentModePreference>(preference);
  }
  return vsync ? PresentModePreference::Fifo : PresentModePreference::Immediate;
}

void SetPresentModeOverride(PresentModePreference preference) {
  g_presentModeOverride.store(static_cast<int>(preference), std::memory_order_relaxed);
  g_presentModeGeneration.fetch_add(1, std::memory_order_relaxed);
}

std::uint32_t PresentModeGeneration() {
  return g_presentModeGeneration.load(std::memory_order_relaxed);
}

VkPresentModeKHR ChoosePresentMode(std::span<const VkPresentModeKHR> available, PresentModePreference preference) {
  switch (preference) {
  case PresentModePreference::Mailbox:
    if (Contains(available, VK_PRESENT_MODE_MAILBOX_KHR)) {
      return VK_PRESENT_MODE_MAILBOX_KHR;
    }
    if (Contains(available, VK_PRESENT_MODE_IMMEDIATE_KHR)) {
      return VK_PRESENT_MODE_IMMEDIATE_KHR;
    }
    break;
  case PresentModePreference::Immediate:
    if (Contains(available, VK_PRESENT_MODE_IMMEDIATE_KHR)) {
      return VK_PRESENT_MODE_IMMEDIATE_KHR;
    }
    if (Contains(available, VK_PRESENT_MODE_MAILBOX_KHR)) {
      return VK_PRESENT_MODE_MAILBOX_KHR;
    }
    break;
  case PresentModePreference::Fifo:
    break;
  }
  return VK_PRESENT_MODE_FIFO_KHR;
}

VkExtent2D ChooseExtent(const VkSurfaceCapabilitiesKHR& capabilities, VkExtent2D desired) {
  // A defined currentExtent means the surface size is fixed by the window.
  if (capabilities.currentExtent.width != UINT32_MAX) {
    return capabilities.currentExtent;
  }
  return {std::clamp(desired.width, capabilities.minImageExtent.width, capabilities.maxImageExtent.width),
          std::clamp(desired.height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height)};
}

Swapchain::Swapchain(const VulkanDevice& device, VkSurfaceKHR surface) : device_(device), surface_(surface) {}

Swapchain::~Swapchain() {
  DestroyViews();
  if (swapchain_ != VK_NULL_HANDLE) {
    vkDestroySwapchainKHR(device_.Handle(), swapchain_, nullptr);
  }
}

void Swapchain::DestroyViews() {
  for (VkImageView view : views_) {
    vkDestroyImageView(device_.Handle(), view, nullptr);
  }
  views_.clear();
  images_.clear();
}

bool Swapchain::Recreate(VkExtent2D desiredExtent, PresentModePreference presentModePreference) {
  const VkPhysicalDevice physical = device_.Physical();

  VkSurfaceCapabilitiesKHR capabilities{};
  PORT_VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, surface_, &capabilities));
  const VkExtent2D extent = ChooseExtent(capabilities, desiredExtent);
  if (extent.width == 0 || extent.height == 0) {
    return false;
  }

  std::uint32_t formatCount = 0;
  PORT_VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface_, &formatCount, nullptr));
  std::vector<VkSurfaceFormatKHR> formats(formatCount);
  PORT_VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface_, &formatCount, formats.data()));

  std::uint32_t modeCount = 0;
  PORT_VK_CHECK(vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface_, &modeCount, nullptr));
  std::vector<VkPresentModeKHR> modes(modeCount);
  PORT_VK_CHECK(vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface_, &modeCount, modes.data()));

  const VkSurfaceFormatKHR format = ChooseSurfaceFormat(formats);
  const VkPresentModeKHR presentMode = ChoosePresentMode(modes, presentModePreference);

  std::uint32_t imageCount = capabilities.minImageCount + 1;
  if (capabilities.maxImageCount != 0) {
    imageCount = std::min(imageCount, capabilities.maxImageCount);
  }

  // Transfer usages are for screenshots (copy out) and clears/blits later.
  VkImageUsageFlags usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
  usage |= capabilities.supportedUsageFlags & (VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);

  VkCompositeAlphaFlagBitsKHR compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
  if ((capabilities.supportedCompositeAlpha & compositeAlpha) == 0) {
    for (VkCompositeAlphaFlagBitsKHR candidate : {VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                                                   VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR}) {
      if ((capabilities.supportedCompositeAlpha & candidate) != 0) {
        compositeAlpha = candidate;
        break;
      }
    }
  }

  VkSwapchainCreateInfoKHR createInfo{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
  createInfo.surface = surface_;
  createInfo.minImageCount = imageCount;
  createInfo.imageFormat = format.format;
  createInfo.imageColorSpace = format.colorSpace;
  createInfo.imageExtent = extent;
  createInfo.imageArrayLayers = 1;
  createInfo.imageUsage = usage;
  const std::uint32_t families[] = {device_.GraphicsFamily(), device_.PresentFamily()};
  if (families[0] != families[1]) {
    createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
    createInfo.queueFamilyIndexCount = 2;
    createInfo.pQueueFamilyIndices = families;
  } else {
    createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
  }
  createInfo.preTransform = capabilities.currentTransform;
  createInfo.compositeAlpha = compositeAlpha;
  createInfo.presentMode = presentMode;
  createInfo.clipped = VK_TRUE;
  createInfo.oldSwapchain = swapchain_;

  VkSwapchainKHR swapchain = VK_NULL_HANDLE;
  PORT_VK_CHECK(vkCreateSwapchainKHR(device_.Handle(), &createInfo, nullptr, &swapchain));

  DestroyViews();
  if (swapchain_ != VK_NULL_HANDLE) {
    vkDestroySwapchainKHR(device_.Handle(), swapchain_, nullptr);
  }
  swapchain_ = swapchain;
  format_ = format;
  extent_ = extent;
  presentMode_ = presentMode;

  std::uint32_t count = 0;
  PORT_VK_CHECK(vkGetSwapchainImagesKHR(device_.Handle(), swapchain_, &count, nullptr));
  images_.resize(count);
  PORT_VK_CHECK(vkGetSwapchainImagesKHR(device_.Handle(), swapchain_, &count, images_.data()));

  views_.reserve(count);
  for (VkImage image : images_) {
    VkImageViewCreateInfo viewInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    viewInfo.image = image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format_.format;
    viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkImageView view = VK_NULL_HANDLE;
    PORT_VK_CHECK(vkCreateImageView(device_.Handle(), &viewInfo, nullptr, &view));
    views_.push_back(view);
  }

  ++generation_;
  PORT_LOG_INFO("Swapchain %ux%u, %u images, format %d, present mode %s", extent_.width, extent_.height, count,
                static_cast<int>(format_.format), PresentModeName(presentMode_));
  return true;
}

}  // namespace port::vk
