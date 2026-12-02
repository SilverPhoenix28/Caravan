// Headless Vulkan bring-up: instance + device without a window, clear an image,
// read it back and compare. Runs under lavapipe / SwiftShader in CI and is
// skipped (exit 77) when no Vulkan driver is present.
//
// With RODECOMP_VK_VALIDATION=1 the test also fails on any validation error.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>

#include "render/vulkan/VkCommon.h"
#include "render/vulkan/VulkanDevice.h"
#include "render/vulkan/VulkanInstance.h"
#include "tests/TestMain.h"

namespace {

constexpr std::uint32_t kSize = 16;
constexpr VkFormat kFormat = VK_FORMAT_R8G8B8A8_UNORM;

// The swapchain clears with the same kind of float colour. Values chosen to be
// exact in 8-bit UNORM (51 / 255 = 0.2).
constexpr float kClear[4] = {1.0f, 0.0f, 0.2f, 1.0f};
constexpr std::uint8_t kExpected[4] = {255, 0, 51, 255};

void RunClear(const port::vk::VulkanDevice& device) {
  const VkDevice handle = device.Handle();

  VkImageCreateInfo imageInfo{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  imageInfo.imageType = VK_IMAGE_TYPE_2D;
  imageInfo.format = kFormat;
  imageInfo.extent = {kSize, kSize, 1};
  imageInfo.mipLevels = 1;
  imageInfo.arrayLayers = 1;
  imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
  imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
  imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  VkImage image = VK_NULL_HANDLE;
  PORT_VK_CHECK(vkCreateImage(handle, &imageInfo, nullptr, &image));

  VkMemoryRequirements imageRequirements{};
  vkGetImageMemoryRequirements(handle, image, &imageRequirements);
  VkMemoryAllocateInfo imageAllocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  imageAllocation.allocationSize = imageRequirements.size;
  imageAllocation.memoryTypeIndex = device.FindMemoryType(imageRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  VkDeviceMemory imageMemory = VK_NULL_HANDLE;
  PORT_VK_CHECK(vkAllocateMemory(handle, &imageAllocation, nullptr, &imageMemory));
  PORT_VK_CHECK(vkBindImageMemory(handle, image, imageMemory, 0));

  const VkDeviceSize bufferSize = kSize * kSize * 4;
  VkBufferCreateInfo bufferInfo{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bufferInfo.size = bufferSize;
  bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  VkBuffer buffer = VK_NULL_HANDLE;
  PORT_VK_CHECK(vkCreateBuffer(handle, &bufferInfo, nullptr, &buffer));

  VkMemoryRequirements bufferRequirements{};
  vkGetBufferMemoryRequirements(handle, buffer, &bufferRequirements);
  VkMemoryAllocateInfo bufferAllocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  bufferAllocation.allocationSize = bufferRequirements.size;
  bufferAllocation.memoryTypeIndex = device.FindMemoryType(
      bufferRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  VkDeviceMemory bufferMemory = VK_NULL_HANDLE;
  PORT_VK_CHECK(vkAllocateMemory(handle, &bufferAllocation, nullptr, &bufferMemory));
  PORT_VK_CHECK(vkBindBufferMemory(handle, buffer, bufferMemory, 0));

  VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  poolInfo.queueFamilyIndex = device.GraphicsFamily();
  VkCommandPool pool = VK_NULL_HANDLE;
  PORT_VK_CHECK(vkCreateCommandPool(handle, &poolInfo, nullptr, &pool));
  VkCommandBufferAllocateInfo allocateInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  allocateInfo.commandPool = pool;
  allocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  allocateInfo.commandBufferCount = 1;
  VkCommandBuffer commands = VK_NULL_HANDLE;
  PORT_VK_CHECK(vkAllocateCommandBuffers(handle, &allocateInfo, &commands));

  VkCommandBufferBeginInfo beginInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  PORT_VK_CHECK(vkBeginCommandBuffer(commands, &beginInfo));

  const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  VkImageMemoryBarrier toTransferDst{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  toTransferDst.srcAccessMask = 0;
  toTransferDst.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  toTransferDst.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  toTransferDst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  toTransferDst.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  toTransferDst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  toTransferDst.image = image;
  toTransferDst.subresourceRange = range;
  vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                       &toTransferDst);

  VkClearColorValue clear{};
  std::memcpy(clear.float32, kClear, sizeof(kClear));
  vkCmdClearColorImage(commands, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clear, 1, &range);

  VkImageMemoryBarrier toTransferSrc = toTransferDst;
  toTransferSrc.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  toTransferSrc.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
  toTransferSrc.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  toTransferSrc.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                       &toTransferSrc);

  VkBufferImageCopy copy{};
  copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  copy.imageExtent = {kSize, kSize, 1};
  vkCmdCopyImageToBuffer(commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &copy);

  VkBufferMemoryBarrier toHost{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
  toHost.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  toHost.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
  toHost.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  toHost.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  toHost.buffer = buffer;
  toHost.size = VK_WHOLE_SIZE;
  vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &toHost, 0, nullptr);

  PORT_VK_CHECK(vkEndCommandBuffer(commands));

  VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VkFence fence = VK_NULL_HANDLE;
  PORT_VK_CHECK(vkCreateFence(handle, &fenceInfo, nullptr, &fence));
  VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.commandBufferCount = 1;
  submit.pCommandBuffers = &commands;
  PORT_VK_CHECK(vkQueueSubmit(device.GraphicsQueue(), 1, &submit, fence));
  PORT_VK_CHECK(vkWaitForFences(handle, 1, &fence, VK_TRUE, UINT64_MAX));

  void* mapped = nullptr;
  PORT_VK_CHECK(vkMapMemory(handle, bufferMemory, 0, VK_WHOLE_SIZE, 0, &mapped));
  const auto* pixels = static_cast<const std::uint8_t*>(mapped);
  int mismatches = 0;
  for (std::uint32_t pixel = 0; pixel < kSize * kSize; ++pixel) {
    if (std::memcmp(pixels + pixel * 4, kExpected, 4) != 0) {
      ++mismatches;
    }
  }
  if (mismatches != 0) {
    std::fprintf(stderr, "first pixel is %u,%u,%u,%u\n", pixels[0], pixels[1], pixels[2], pixels[3]);
  }
  PORT_CHECK(mismatches == 0);
  vkUnmapMemory(handle, bufferMemory);

  vkDestroyFence(handle, fence, nullptr);
  vkDestroyCommandPool(handle, pool, nullptr);
  vkDestroyBuffer(handle, buffer, nullptr);
  vkFreeMemory(handle, bufferMemory, nullptr);
  vkDestroyImage(handle, image, nullptr);
  vkFreeMemory(handle, imageMemory, nullptr);
}

}  // namespace

int main() {
  port::vk::InstanceConfig config;
  config.applicationName = "rodecomp-port-test";
  config.validation = port::vk::ValidationRequestedByEnvironment();

  std::optional<port::vk::VulkanInstance> instance;
  try {
    instance.emplace(config);
  } catch (const port::vk::VulkanError& error) {
    std::fprintf(stderr, "skipped: %s\n", error.what());
    return port::test::NoGpuExitCode();
  }

  try {
    std::optional<port::vk::VulkanDevice> device;
    try {
      device.emplace(*instance, VK_NULL_HANDLE);
    } catch (const port::vk::VulkanError& error) {
      if (error.Result() == VK_ERROR_INCOMPATIBLE_DRIVER) {
        std::fprintf(stderr, "skipped: %s\n", error.what());
        return port::test::NoGpuExitCode();
      }
      throw;
    }
    RunClear(*device);
  } catch (const std::exception& error) {
    std::fprintf(stderr, "error: %s\n", error.what());
    return 1;
  }

  const std::uint32_t validationErrors = instance->ValidationErrorCount();
  instance.reset();
  PORT_CHECK(validationErrors == 0);
  return port::test::Finish();
}
