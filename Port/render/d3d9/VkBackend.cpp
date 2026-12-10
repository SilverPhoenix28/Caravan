// See VkBackend.h.

// Windows: the surface comes from the client's HWND (VK_KHR_win32_surface), so
// the Win32 Vulkan declarations are needed before the first Vulkan header.
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#define VK_USE_PLATFORM_WIN32_KHR
#endif

#include "render/d3d9/VkBackend.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <map>
#include <stdexcept>

// volk.h (via VkBackend.h) comes first so SDL sees the real Vulkan types.
#include <SDL3/SDL_vulkan.h>

#include "platform/Log.h"
#include "render/d3d9/shaders/FixedFunctionSpirv.h"
#include "render/vulkan/Swapchain.h"
#include "render/vulkan/VkCommon.h"
#include "render/vulkan/VulkanDevice.h"
#include "render/vulkan/VulkanInstance.h"

namespace port::d3d9vk {

namespace {

constexpr VkFormat kColorFormat = VK_FORMAT_B8G8R8A8_UNORM;
constexpr VkDeviceSize kMemoryBlockSize = 64ull << 20;
constexpr VkDeviceSize kScratchChunkSize = 16ull << 20;
constexpr std::uint32_t kFramesInFlight = 2;
constexpr std::uint32_t kAbsent = 0xFFFFFFFFu;

// 64-bit FNV-1a over raw bytes (keys are plain structs without padding holes
// that matter: they are value-initialised before use).
std::size_t HashBytes(const void* data, std::size_t size) {
  std::uint64_t hash = 1469598103934665603ull;
  const auto* bytes = static_cast<const unsigned char*>(data);
  for (std::size_t index = 0; index < size; ++index) {
    hash = (hash ^ bytes[index]) * 1099511628211ull;
  }
  return static_cast<std::size_t>(hash);
}

VkClearColorValue ColorValue(std::uint32_t argb) {
  VkClearColorValue value{};
  value.float32[0] = static_cast<float>((argb >> 16) & 0xFF) / 255.0f;
  value.float32[1] = static_cast<float>((argb >> 8) & 0xFF) / 255.0f;
  value.float32[2] = static_cast<float>(argb & 0xFF) / 255.0f;
  value.float32[3] = static_cast<float>(argb >> 24) / 255.0f;
  return value;
}

}  // namespace

// --- internal types -----------------------------------------------------------------

struct MemoryBlock {
  VkDeviceMemory memory = VK_NULL_HANDLE;
  std::uint32_t typeIndex = 0;
  VkDeviceSize size = 0;
  bool dedicated = false;
  void* mapped = nullptr;
  // Free ranges by offset -> size, coalesced on free.
  std::map<VkDeviceSize, VkDeviceSize> free;
};

class GpuImage {
 public:
  VkImage image = VK_NULL_HANDLE;
  VkImageView view = VK_NULL_HANDLE;
  MemoryAllocation* allocation = nullptr;  // owned
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  ImageUsage usage = ImageUsage::Texture;
  VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
  VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
};

struct VkBackend::Frame {
  VkCommandPool commandPool = VK_NULL_HANDLE;
  VkCommandBuffer commands = VK_NULL_HANDLE;
  VkFence fence = VK_NULL_HANDLE;
  VkSemaphore imageAcquired = VK_NULL_HANDLE;
  struct Chunk {
    VkBuffer buffer = VK_NULL_HANDLE;
    Allocation allocation;
    VkDeviceSize size = 0;
    VkDeviceSize used = 0;
  };
  std::vector<Chunk> chunks;
  std::vector<VkDescriptorPool> descriptorPools;
  std::size_t descriptorPool = 0;
  std::vector<GpuImage*> pendingDestroy;
};

std::size_t VkBackend::PipelineKeyHash::operator()(const PipelineKey& key) const {
  return HashBytes(&key, sizeof(key));
}

// --- construction -------------------------------------------------------------------

VkBackend::VkBackend(const PresentTarget& target, bool vsync) : vsync_(vsync) {
  vk::InstanceConfig config;
  config.applicationName = "Ragnarok";
  config.validation = vk::ValidationRequestedByEnvironment();
  if (target.sdlWindow != nullptr) {
    Uint32 count = 0;
    const char* const* names = SDL_Vulkan_GetInstanceExtensions(&count);
    for (Uint32 index = 0; names != nullptr && index < count; ++index) {
      config.requiredExtensions.push_back(names[index]);
    }
  }
#if defined(_WIN32)
  if (target.win32Window != nullptr) {
    config.requiredExtensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
    config.requiredExtensions.push_back("VK_KHR_win32_surface");
  }
#endif
  instance_ = std::make_unique<vk::VulkanInstance>(config);
  CreateSurface(target);

  device_ = std::make_unique<vk::VulkanDevice>(*instance_, surface_);
  PORT_LOG_INFO("Vulkan renderer: %s (%s)", device_->Info().name.c_str(), surface_ != VK_NULL_HANDLE ? "window" : "headless");
  if (surface_ != VK_NULL_HANDLE) {
    swapchain_ = std::make_unique<vk::Swapchain>(*device_, surface_);
  }
  CreateDeviceObjects();
}

void VkBackend::CreateSurface(const PresentTarget& target) {
#if defined(_WIN32)
  if (target.win32Window != nullptr) {
    auto create = reinterpret_cast<PFN_vkCreateWin32SurfaceKHR>(vkGetInstanceProcAddr(instance_->Handle(), "vkCreateWin32SurfaceKHR"));
    VkWin32SurfaceCreateInfoKHR info{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
    info.hinstance = GetModuleHandleW(nullptr);
    info.hwnd = static_cast<HWND>(target.win32Window);
    PORT_VK_CHECK(create(instance_->Handle(), &info, nullptr, &surface_));
    return;
  }
#endif
  if (target.sdlWindow != nullptr) {
    if (!SDL_Vulkan_CreateSurface(target.sdlWindow, instance_->Handle(), nullptr, &surface_)) {
      PORT_LOG_WARN("SDL_Vulkan_CreateSurface failed (%s): rendering headless", SDL_GetError());
      surface_ = VK_NULL_HANDLE;
    }
  }
}

void VkBackend::CreateDeviceObjects() {
  const VkDevice device = device_->Handle();

  // Depth: D24S8 like the original, else a 32-bit float depth.
  for (VkFormat candidate : {VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D32_SFLOAT}) {
    VkFormatProperties properties;
    vkGetPhysicalDeviceFormatProperties(device_->Physical(), candidate, &properties);
    if ((properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0) {
      depthFormat_ = candidate;
      break;
    }
  }
  depthAspect_ = VK_IMAGE_ASPECT_DEPTH_BIT | (depthFormat_ == VK_FORMAT_D32_SFLOAT ? 0 : VK_IMAGE_ASPECT_STENCIL_BIT);

  CreatePipelineLayout();
  CreateRenderPasses();

  VkPipelineCacheCreateInfo cacheInfo{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
  PORT_VK_CHECK(vkCreatePipelineCache(device, &cacheInfo, nullptr, &pipelineCache_));

  for (std::uint32_t index = 0; index < kFramesInFlight; ++index) {
    auto frame = std::make_unique<Frame>();
    VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    poolInfo.queueFamilyIndex = device_->GraphicsFamily();
    PORT_VK_CHECK(vkCreateCommandPool(device, &poolInfo, nullptr, &frame->commandPool));
    VkCommandBufferAllocateInfo allocateInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    allocateInfo.commandPool = frame->commandPool;
    allocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocateInfo.commandBufferCount = 1;
    PORT_VK_CHECK(vkAllocateCommandBuffers(device, &allocateInfo, &frame->commands));
    VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    PORT_VK_CHECK(vkCreateFence(device, &fenceInfo, nullptr, &frame->fence));
    VkSemaphoreCreateInfo semaphoreInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    PORT_VK_CHECK(vkCreateSemaphore(device, &semaphoreInfo, nullptr, &frame->imageAcquired));
    frames_.push_back(std::move(frame));
  }

  // Unbound texture stages read white, like Direct3D 9's fixed function.
  whiteTexture_ = CreateImage(1, 1, ImageUsage::Texture);
  const std::uint32_t white = 0xFFFFFFFFu;
  Upload(whiteTexture_, Rect{0, 0, 1, 1}, &white, 4);
}

void VkBackend::CreatePipelineLayout() {
  const VkDevice device = device_->Handle();
  VkDescriptorSetLayoutBinding bindings[2] = {};
  for (std::uint32_t index = 0; index < 2; ++index) {
    bindings[index].binding = index;
    bindings[index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[index].descriptorCount = 1;
    bindings[index].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
  }
  VkDescriptorSetLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  layoutInfo.bindingCount = 2;
  layoutInfo.pBindings = bindings;
  PORT_VK_CHECK(vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &descriptorLayout_));

  VkPushConstantRange range{};
  range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
  range.size = sizeof(FixedFunctionConstants);
  VkPipelineLayoutCreateInfo pipelineInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pipelineInfo.setLayoutCount = 1;
  pipelineInfo.pSetLayouts = &descriptorLayout_;
  pipelineInfo.pushConstantRangeCount = 1;
  pipelineInfo.pPushConstantRanges = &range;
  PORT_VK_CHECK(vkCreatePipelineLayout(device, &pipelineInfo, nullptr, &pipelineLayout_));

  VkShaderModuleCreateInfo shaderInfo{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  shaderInfo.codeSize = sizeof(kFixedFunctionVert);
  shaderInfo.pCode = kFixedFunctionVert;
  PORT_VK_CHECK(vkCreateShaderModule(device, &shaderInfo, nullptr, &vertexShader_));
  shaderInfo.codeSize = sizeof(kFixedFunctionFrag);
  shaderInfo.pCode = kFixedFunctionFrag;
  PORT_VK_CHECK(vkCreateShaderModule(device, &shaderInfo, nullptr, &fragmentShader_));
}

void VkBackend::CreateRenderPasses() {
  // Both passes load and store everything: clears are explicit
  // (vkCmdClearAttachments), and passes are split around transfers.
  VkAttachmentDescription attachments[2] = {};
  attachments[0].format = kColorFormat;
  attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
  attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
  attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
  attachments[0].initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  attachments[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  attachments[1] = attachments[0];
  attachments[1].format = depthFormat_;
  attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
  attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
  attachments[1].initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

  VkAttachmentReference colorReference{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
  VkAttachmentReference depthReference{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
  VkSubpassDescription subpass{};
  subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
  subpass.colorAttachmentCount = 1;
  subpass.pColorAttachments = &colorReference;

  VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
  info.attachmentCount = 1;
  info.pAttachments = attachments;
  info.subpassCount = 1;
  info.pSubpasses = &subpass;
  PORT_VK_CHECK(vkCreateRenderPass(device_->Handle(), &info, nullptr, &colorPass_));

  subpass.pDepthStencilAttachment = &depthReference;
  info.attachmentCount = 2;
  PORT_VK_CHECK(vkCreateRenderPass(device_->Handle(), &info, nullptr, &colorDepthPass_));
}

VkBackend::~VkBackend() {
  if (!device_) {
    return;
  }
  if (recording_) {
    SubmitAndWait();
  }
  device_->WaitIdle();
  const VkDevice device = device_->Handle();
  for (auto& frame : frames_) {
    for (GpuImage* image : frame->pendingDestroy) {
      DestroyImageNow(image);
    }
    for (auto& chunk : frame->chunks) {
      vkDestroyBuffer(device, chunk.buffer, nullptr);
      Free(chunk.allocation);
    }
    for (VkDescriptorPool pool : frame->descriptorPools) {
      vkDestroyDescriptorPool(device, pool, nullptr);
    }
    vkDestroySemaphore(device, frame->imageAcquired, nullptr);
    vkDestroyFence(device, frame->fence, nullptr);
    vkDestroyCommandPool(device, frame->commandPool, nullptr);
  }
  for (GpuImage* image : std::vector<GpuImage*>(liveImages_)) {
    DestroyImageNow(image);
  }
  for (VkSemaphore semaphore : renderFinished_) {
    vkDestroySemaphore(device, semaphore, nullptr);
  }
  for (auto& [key, pipeline] : pipelines_) {
    vkDestroyPipeline(device, pipeline, nullptr);
  }
  for (auto& [desc, sampler] : samplers_) {
    vkDestroySampler(device, sampler, nullptr);
  }
  vkDestroyPipelineCache(device, pipelineCache_, nullptr);
  vkDestroyRenderPass(device, colorPass_, nullptr);
  vkDestroyRenderPass(device, colorDepthPass_, nullptr);
  vkDestroyShaderModule(device, vertexShader_, nullptr);
  vkDestroyShaderModule(device, fragmentShader_, nullptr);
  vkDestroyPipelineLayout(device, pipelineLayout_, nullptr);
  vkDestroyDescriptorSetLayout(device, descriptorLayout_, nullptr);
  for (auto& block : memoryBlocks_) {
    vkFreeMemory(device, block->memory, nullptr);
  }
  swapchain_.reset();
  device_.reset();
  if (surface_ != VK_NULL_HANDLE) {
    vkDestroySurfaceKHR(instance_->Handle(), surface_, nullptr);
  }
  instance_.reset();
}

const char* VkBackend::DeviceName() const {
  return device_->Info().name.c_str();
}

std::uint32_t VkBackend::MaxImageDimension() const {
  return device_->Properties().limits.maxImageDimension2D;
}

// --- memory ---------------------------------------------------------------------------

VkBackend::Allocation VkBackend::Allocate(const VkMemoryRequirements& requirements, VkMemoryPropertyFlags properties) {
  const std::uint32_t typeIndex = device_->FindMemoryType(requirements.memoryTypeBits, properties);
  const bool hostVisible = (properties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0;
  const auto newBlock = [&](VkDeviceSize size, bool dedicated) {
    auto block = std::make_unique<MemoryBlock>();
    VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    info.allocationSize = size;
    info.memoryTypeIndex = typeIndex;
    PORT_VK_CHECK(vkAllocateMemory(device_->Handle(), &info, nullptr, &block->memory));
    block->typeIndex = typeIndex;
    block->size = size;
    block->dedicated = dedicated;
    if (hostVisible) {
      PORT_VK_CHECK(vkMapMemory(device_->Handle(), block->memory, 0, VK_WHOLE_SIZE, 0, &block->mapped));
    }
    block->free.emplace(0, size);
    memoryBlocks_.push_back(std::move(block));
    return memoryBlocks_.back().get();
  };

  if (requirements.size > kMemoryBlockSize / 2) {
    MemoryBlock* block = newBlock(requirements.size, true);
    block->free.clear();
    return Allocation{block, 0, requirements.size};
  }
  const VkDeviceSize alignment = std::max<VkDeviceSize>(requirements.alignment,
                                                        device_->Properties().limits.bufferImageGranularity);
  for (int attempt = 0; attempt < 2; ++attempt) {
    for (auto& block : memoryBlocks_) {
      if (block->dedicated || block->typeIndex != typeIndex || (block->mapped != nullptr) != hostVisible) {
        continue;
      }
      for (auto it = block->free.begin(); it != block->free.end(); ++it) {
        const VkDeviceSize start = (it->first + alignment - 1) / alignment * alignment;
        const VkDeviceSize end = it->first + it->second;
        if (start + requirements.size > end) {
          continue;
        }
        const VkDeviceSize rangeStart = it->first;
        block->free.erase(it);
        if (start > rangeStart) {
          block->free.emplace(rangeStart, start - rangeStart);
        }
        if (start + requirements.size < end) {
          block->free.emplace(start + requirements.size, end - (start + requirements.size));
        }
        return Allocation{block.get(), start, requirements.size};
      }
    }
    newBlock(kMemoryBlockSize, false);
  }
  throw vk::VulkanError(VK_ERROR_OUT_OF_DEVICE_MEMORY, "memory block allocation");
}

void VkBackend::Free(const Allocation& allocation) {
  MemoryBlock* block = allocation.block;
  if (block == nullptr) {
    return;
  }
  if (block->dedicated) {
    vkFreeMemory(device_->Handle(), block->memory, nullptr);
    memoryBlocks_.erase(std::find_if(memoryBlocks_.begin(), memoryBlocks_.end(),
                                     [block](const std::unique_ptr<MemoryBlock>& entry) { return entry.get() == block; }));
    return;
  }
  auto [it, inserted] = block->free.emplace(allocation.offset, allocation.size);
  // Merge with the following and preceding free ranges.
  auto next = std::next(it);
  if (next != block->free.end() && it->first + it->second == next->first) {
    it->second += next->second;
    block->free.erase(next);
  }
  if (it != block->free.begin()) {
    auto previous = std::prev(it);
    if (previous->first + previous->second == it->first) {
      previous->second += it->second;
      block->free.erase(it);
    }
  }
}

// --- images -----------------------------------------------------------------------------

GpuImage* VkBackend::CreateImage(std::uint32_t width, std::uint32_t height, ImageUsage usage) {
  auto* image = new GpuImage;
  image->width = std::max(width, 1u);
  image->height = std::max(height, 1u);
  image->usage = usage;
  const bool depth = usage == ImageUsage::Depth;
  image->aspect = depth ? depthAspect_ : VK_IMAGE_ASPECT_COLOR_BIT;

  VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  info.imageType = VK_IMAGE_TYPE_2D;
  info.format = depth ? depthFormat_ : kColorFormat;
  info.extent = {image->width, image->height, 1};
  info.mipLevels = 1;
  info.arrayLayers = 1;
  info.samples = VK_SAMPLE_COUNT_1_BIT;
  info.tiling = VK_IMAGE_TILING_OPTIMAL;
  info.usage = depth ? (VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)
                     : (VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
  info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  PORT_VK_CHECK(vkCreateImage(device_->Handle(), &info, nullptr, &image->image));

  VkMemoryRequirements requirements;
  vkGetImageMemoryRequirements(device_->Handle(), image->image, &requirements);
  image->allocation = new Allocation(Allocate(requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT));
  PORT_VK_CHECK(vkBindImageMemory(device_->Handle(), image->image, image->allocation->block->memory, image->allocation->offset));

  VkImageViewCreateInfo viewInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  viewInfo.image = image->image;
  viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
  viewInfo.format = info.format;
  viewInfo.subresourceRange = {image->aspect, 0, 1, 0, 1};
  PORT_VK_CHECK(vkCreateImageView(device_->Handle(), &viewInfo, nullptr, &image->view));
  liveImages_.push_back(image);

  // Defined contents from the start: transparent black (depth: 1.0).
  BeginRecording();
  EndPass();
  if (depth) {
    Transition(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkClearDepthStencilValue value{1.0f, 0};
    VkImageSubresourceRange range{image->aspect, 0, 1, 0, 1};
    vkCmdClearDepthStencilImage(frames_[frameIndex_]->commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &range);
  } else {
    Fill(image, Rect{0, 0, static_cast<std::int32_t>(image->width), static_cast<std::int32_t>(image->height)}, 0);
  }
  return image;
}

void VkBackend::DestroyImage(GpuImage* image) {
  if (image == nullptr) {
    return;
  }
  if (image == targetColor_ || image == targetDepth_) {
    EndPass();
    if (image == targetColor_) targetColor_ = nullptr;
    if (image == targetDepth_) targetDepth_ = nullptr;
  }
  if (recording_) {
    frames_[frameIndex_]->pendingDestroy.push_back(image);
  } else {
    // The last frame that may use it is the previous one.
    frames_[(frameIndex_ + kFramesInFlight - 1) % kFramesInFlight]->pendingDestroy.push_back(image);
  }
}

void VkBackend::DestroyImageNow(GpuImage* image) {
  const VkDevice device = device_->Handle();
  for (auto it = framebuffers_.begin(); it != framebuffers_.end();) {
    if (it->color == image || it->depth == image) {
      vkDestroyFramebuffer(device, it->framebuffer, nullptr);
      it = framebuffers_.erase(it);
    } else {
      ++it;
    }
  }
  vkDestroyImageView(device, image->view, nullptr);
  vkDestroyImage(device, image->image, nullptr);
  Free(*image->allocation);
  delete image->allocation;
  liveImages_.erase(std::find(liveImages_.begin(), liveImages_.end(), image));
  delete image;
}

std::uint32_t VkBackend::Width(const GpuImage* image) const {
  return image->width;
}

std::uint32_t VkBackend::Height(const GpuImage* image) const {
  return image->height;
}

// --- command stream ---------------------------------------------------------------------

void VkBackend::BeginRecording() {
  if (recording_) {
    return;
  }
  Frame& frame = *frames_[frameIndex_];
  const VkDevice device = device_->Handle();
  PORT_VK_CHECK(vkWaitForFences(device, 1, &frame.fence, VK_TRUE, UINT64_MAX));
  PORT_VK_CHECK(vkResetFences(device, 1, &frame.fence));
  PORT_VK_CHECK(vkResetCommandPool(device, frame.commandPool, 0));
  for (VkDescriptorPool pool : frame.descriptorPools) {
    vkResetDescriptorPool(device, pool, 0);
  }
  frame.descriptorPool = 0;
  for (auto& chunk : frame.chunks) {
    chunk.used = 0;
  }
  std::vector<GpuImage*> destroy;
  destroy.swap(frame.pendingDestroy);
  for (GpuImage* image : destroy) {
    DestroyImageNow(image);
  }
  VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  PORT_VK_CHECK(vkBeginCommandBuffer(frame.commands, &begin));
  recording_ = true;
  boundPipeline_ = VK_NULL_HANDLE;
}

void VkBackend::SubmitAndWait() {
  if (!recording_) {
    return;
  }
  EndPass();
  Frame& frame = *frames_[frameIndex_];
  PORT_VK_CHECK(vkEndCommandBuffer(frame.commands));
  VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.commandBufferCount = 1;
  submit.pCommandBuffers = &frame.commands;
  PORT_VK_CHECK(vkQueueSubmit(device_->GraphicsQueue(), 1, &submit, frame.fence));
  PORT_VK_CHECK(vkWaitForFences(device_->Handle(), 1, &frame.fence, VK_TRUE, UINT64_MAX));
  recording_ = false;
}

void VkBackend::Transition(GpuImage* image, VkImageLayout layout) {
  // Coarse but always correct: wait for all prior work, make it visible to all
  // later work. The client's frames are small enough for this not to matter.
  // Also when the layout does not change: the barrier then orders writes to
  // the same image across operations. The render passes declare no subpass
  // dependencies, and the client's frame is split into many passes around
  // texture uploads, so BeginPass relies on this barrier between consecutive
  // passes on the same color and depth images. Without it the passes race;
  // on GPUs with compressed render targets (seen on an RDNA4 Radeon) whole
  // tiles of depth and color were lost, showing as black blocks over the
  // world and the UI.
  VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  barrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
  barrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  barrier.oldLayout = image->layout;
  barrier.newLayout = layout;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.image = image->image;
  barrier.subresourceRange = {image->aspect, 0, 1, 0, 1};
  vkCmdPipelineBarrier(frames_[frameIndex_]->commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0,
                       nullptr, 0, nullptr, 1, &barrier);
  image->layout = layout;
}

VkBackend::Scratch VkBackend::AllocateScratch(VkDeviceSize size, VkDeviceSize alignment) {
  Frame& frame = *frames_[frameIndex_];
  for (auto& chunk : frame.chunks) {
    const VkDeviceSize offset = (chunk.used + alignment - 1) / alignment * alignment;
    if (offset + size <= chunk.size) {
      chunk.used = offset + size;
      return Scratch{chunk.buffer, offset, static_cast<char*>(chunk.allocation.block->mapped) + chunk.allocation.offset + offset};
    }
  }
  Frame::Chunk chunk;
  chunk.size = std::max(kScratchChunkSize, size);
  VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  info.size = chunk.size;
  info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
               VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
  info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  PORT_VK_CHECK(vkCreateBuffer(device_->Handle(), &info, nullptr, &chunk.buffer));
  VkMemoryRequirements requirements;
  vkGetBufferMemoryRequirements(device_->Handle(), chunk.buffer, &requirements);
  chunk.allocation = Allocate(requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  PORT_VK_CHECK(vkBindBufferMemory(device_->Handle(), chunk.buffer, chunk.allocation.block->memory, chunk.allocation.offset));
  chunk.used = size;
  frame.chunks.push_back(chunk);
  return Scratch{chunk.buffer, 0, static_cast<char*>(chunk.allocation.block->mapped) + chunk.allocation.offset};
}

// --- transfers --------------------------------------------------------------------------

void VkBackend::Upload(GpuImage* image, const Rect& region, const void* pixels, std::uint32_t pitch) {
  const std::int32_t width = region.right - region.left;
  const std::int32_t height = region.bottom - region.top;
  if (width <= 0 || height <= 0) {
    return;
  }
  BeginRecording();
  EndPass();
  const VkDeviceSize rowBytes = static_cast<VkDeviceSize>(width) * 4;
  Scratch scratch = AllocateScratch(rowBytes * height, 16);
  for (std::int32_t row = 0; row < height; ++row) {
    std::memcpy(static_cast<char*>(scratch.data) + row * rowBytes, static_cast<const char*>(pixels) + static_cast<std::size_t>(row) * pitch,
                rowBytes);
  }
  Transition(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  VkBufferImageCopy copy{};
  copy.bufferOffset = scratch.offset;
  copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  copy.imageOffset = {region.left, region.top, 0};
  copy.imageExtent = {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), 1};
  vkCmdCopyBufferToImage(frames_[frameIndex_]->commands, scratch.buffer, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
}

void VkBackend::Read(GpuImage* image, void* pixels) {
  BeginRecording();
  EndPass();
  const VkDeviceSize size = static_cast<VkDeviceSize>(image->width) * image->height * 4;
  Scratch scratch = AllocateScratch(size, 16);
  Transition(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  VkBufferImageCopy copy{};
  copy.bufferOffset = scratch.offset;
  copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  copy.imageExtent = {image->width, image->height, 1};
  vkCmdCopyImageToBuffer(frames_[frameIndex_]->commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, scratch.buffer, 1, &copy);
  SubmitAndWait();
  std::memcpy(pixels, scratch.data, size);
}

void VkBackend::Blit(GpuImage* source, const Rect& sourceRect, GpuImage* destination, const Rect& destinationRect, bool linear) {
  if (sourceRect.right <= sourceRect.left || sourceRect.bottom <= sourceRect.top || destinationRect.right <= destinationRect.left ||
      destinationRect.bottom <= destinationRect.top) {
    return;
  }
  BeginRecording();
  EndPass();
  VkCommandBuffer commands = frames_[frameIndex_]->commands;
  VkImageBlit blit{};
  blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  blit.srcOffsets[0] = {sourceRect.left, sourceRect.top, 0};
  blit.srcOffsets[1] = {sourceRect.right, sourceRect.bottom, 1};
  blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  blit.dstOffsets[0] = {destinationRect.left, destinationRect.top, 0};
  blit.dstOffsets[1] = {destinationRect.right, destinationRect.bottom, 1};
  const VkFilter filter = linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
  if (source == destination) {
    Transition(source, VK_IMAGE_LAYOUT_GENERAL);
    vkCmdBlitImage(commands, source->image, VK_IMAGE_LAYOUT_GENERAL, destination->image, VK_IMAGE_LAYOUT_GENERAL, 1, &blit, filter);
    return;
  }
  Transition(source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  Transition(destination, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  vkCmdBlitImage(commands, source->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, destination->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                 &blit, filter);
}

void VkBackend::Fill(GpuImage* image, const Rect& region, std::uint32_t argb) {
  const std::int32_t left = std::max(region.left, 0);
  const std::int32_t top = std::max(region.top, 0);
  const std::int32_t right = std::min(region.right, static_cast<std::int32_t>(image->width));
  const std::int32_t bottom = std::min(region.bottom, static_cast<std::int32_t>(image->height));
  if (right <= left || bottom <= top) {
    return;
  }
  BeginRecording();
  EndPass();
  if (left == 0 && top == 0 && right == static_cast<std::int32_t>(image->width) && bottom == static_cast<std::int32_t>(image->height)) {
    Transition(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    const VkClearColorValue value = ColorValue(argb);
    VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(frames_[frameIndex_]->commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &range);
    return;
  }
  const std::uint32_t width = static_cast<std::uint32_t>(right - left);
  std::vector<std::uint32_t> row(width, argb);
  std::vector<std::uint32_t> pixels;
  pixels.reserve(static_cast<std::size_t>(width) * (bottom - top));
  for (std::int32_t y = top; y < bottom; ++y) {
    pixels.insert(pixels.end(), row.begin(), row.end());
  }
  Upload(image, Rect{left, top, right, bottom}, pixels.data(), width * 4);
}

// --- rendering --------------------------------------------------------------------------

void VkBackend::SetTarget(GpuImage* color, GpuImage* depth) {
  if (color == targetColor_ && depth == targetDepth_) {
    return;
  }
  EndPass();
  targetColor_ = color;
  targetDepth_ = depth;
}

VkFramebuffer VkBackend::Framebuffer(GpuImage* color, GpuImage* depth) {
  for (const auto& entry : framebuffers_) {
    if (entry.color == color && entry.depth == depth) {
      return entry.framebuffer;
    }
  }
  VkImageView views[2] = {color->view, depth != nullptr ? depth->view : VK_NULL_HANDLE};
  VkFramebufferCreateInfo info{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
  info.renderPass = depth != nullptr ? colorDepthPass_ : colorPass_;
  info.attachmentCount = depth != nullptr ? 2 : 1;
  info.pAttachments = views;
  info.width = color->width;
  info.height = color->height;
  info.layers = 1;
  VkFramebuffer framebuffer;
  PORT_VK_CHECK(vkCreateFramebuffer(device_->Handle(), &info, nullptr, &framebuffer));
  framebuffers_.push_back(FramebufferEntry{color, depth, framebuffer});
  return framebuffer;
}

void VkBackend::BeginPass() {
  if (passActive_ || targetColor_ == nullptr) {
    return;
  }
  BeginRecording();
  // A depth buffer smaller than the target (Direct3D allows a larger one) is
  // left out of the pass.
  GpuImage* depth = targetDepth_;
  if (depth != nullptr && (depth->width < targetColor_->width || depth->height < targetColor_->height)) {
    depth = nullptr;
  }
  passDepth_ = depth;
  Transition(targetColor_, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
  if (depth != nullptr) {
    Transition(depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
  }
  VkRenderPassBeginInfo begin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
  begin.renderPass = depth != nullptr ? colorDepthPass_ : colorPass_;
  begin.framebuffer = Framebuffer(targetColor_, depth);
  begin.renderArea.extent = {targetColor_->width, targetColor_->height};
  VkCommandBuffer commands = frames_[frameIndex_]->commands;
  vkCmdBeginRenderPass(commands, &begin, VK_SUBPASS_CONTENTS_INLINE);
  VkViewport viewport{0.0f, 0.0f, static_cast<float>(targetColor_->width), static_cast<float>(targetColor_->height), 0.0f, 1.0f};
  vkCmdSetViewport(commands, 0, 1, &viewport);
  VkRect2D scissor{{0, 0}, {targetColor_->width, targetColor_->height}};
  vkCmdSetScissor(commands, 0, 1, &scissor);
  passActive_ = true;
  boundPipeline_ = VK_NULL_HANDLE;
}

void VkBackend::EndPass() {
  if (!passActive_) {
    return;
  }
  vkCmdEndRenderPass(frames_[frameIndex_]->commands);
  passActive_ = false;
}

void VkBackend::Clear(const Rect* rects, std::uint32_t count, bool color, std::uint32_t argb, bool depth, float z, bool stencil,
                      std::uint32_t stencilValue) {
  if (targetColor_ == nullptr) {
    return;
  }
  BeginPass();
  VkClearAttachment attachments[2] = {};
  std::uint32_t attachmentCount = 0;
  if (color) {
    attachments[attachmentCount].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    attachments[attachmentCount].colorAttachment = 0;
    attachments[attachmentCount].clearValue.color = ColorValue(argb);
    ++attachmentCount;
  }
  if ((depth || stencil) && passDepth_ != nullptr) {
    VkImageAspectFlags aspect = 0;
    if (depth) aspect |= VK_IMAGE_ASPECT_DEPTH_BIT;
    if (stencil && (depthAspect_ & VK_IMAGE_ASPECT_STENCIL_BIT) != 0) aspect |= VK_IMAGE_ASPECT_STENCIL_BIT;
    attachments[attachmentCount].aspectMask = aspect;
    attachments[attachmentCount].clearValue.depthStencil = {z, stencilValue};
    ++attachmentCount;
  }
  if (attachmentCount == 0) {
    return;
  }
  const std::int32_t width = static_cast<std::int32_t>(targetColor_->width);
  const std::int32_t height = static_cast<std::int32_t>(targetColor_->height);
  std::vector<VkClearRect> clearRects;
  if (count == 0) {
    clearRects.push_back(VkClearRect{{{0, 0}, {targetColor_->width, targetColor_->height}}, 0, 1});
  }
  for (std::uint32_t index = 0; index < count; ++index) {
    const std::int32_t left = std::clamp(rects[index].left, 0, width);
    const std::int32_t top = std::clamp(rects[index].top, 0, height);
    const std::int32_t right = std::clamp(rects[index].right, 0, width);
    const std::int32_t bottom = std::clamp(rects[index].bottom, 0, height);
    if (right > left && bottom > top) {
      clearRects.push_back(VkClearRect{{{left, top}, {static_cast<std::uint32_t>(right - left), static_cast<std::uint32_t>(bottom - top)}}, 0, 1});
    }
  }
  if (!clearRects.empty()) {
    vkCmdClearAttachments(frames_[frameIndex_]->commands, attachmentCount, attachments, static_cast<std::uint32_t>(clearRects.size()),
                          clearRects.data());
  }
}

VkSampler VkBackend::Sampler(const SamplerDesc& desc) {
  for (const auto& [key, sampler] : samplers_) {
    if (key == desc) {
      return sampler;
    }
  }
  VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  info.magFilter = desc.magFilter;
  info.minFilter = desc.minFilter;
  info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
  info.addressModeU = desc.addressU;
  info.addressModeV = desc.addressV;
  info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  info.borderColor = desc.border;
  info.maxLod = 0.0f;
  VkSampler sampler;
  PORT_VK_CHECK(vkCreateSampler(device_->Handle(), &info, nullptr, &sampler));
  samplers_.emplace_back(desc, sampler);
  return sampler;
}

VkDescriptorSet VkBackend::DescriptorSet(GpuImage* texture0, VkSampler sampler0, GpuImage* texture1, VkSampler sampler1) {
  Frame& frame = *frames_[frameIndex_];
  VkDescriptorSet set = VK_NULL_HANDLE;
  while (set == VK_NULL_HANDLE) {
    if (frame.descriptorPool == frame.descriptorPools.size()) {
      VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 8192};
      VkDescriptorPoolCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
      info.maxSets = 4096;
      info.poolSizeCount = 1;
      info.pPoolSizes = &size;
      VkDescriptorPool pool;
      PORT_VK_CHECK(vkCreateDescriptorPool(device_->Handle(), &info, nullptr, &pool));
      frame.descriptorPools.push_back(pool);
    }
    VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    allocate.descriptorPool = frame.descriptorPools[frame.descriptorPool];
    allocate.descriptorSetCount = 1;
    allocate.pSetLayouts = &descriptorLayout_;
    const VkResult result = vkAllocateDescriptorSets(device_->Handle(), &allocate, &set);
    if (result == VK_ERROR_OUT_OF_POOL_MEMORY || result == VK_ERROR_FRAGMENTED_POOL) {
      set = VK_NULL_HANDLE;
      ++frame.descriptorPool;
    } else {
      PORT_VK_CHECK(result);
    }
  }
  VkDescriptorImageInfo images[2] = {
      {sampler0, texture0->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
      {sampler1, texture1->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
  };
  VkWriteDescriptorSet writes[2] = {};
  for (std::uint32_t index = 0; index < 2; ++index) {
    writes[index].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[index].dstSet = set;
    writes[index].dstBinding = index;
    writes[index].descriptorCount = 1;
    writes[index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[index].pImageInfo = &images[index];
  }
  vkUpdateDescriptorSets(device_->Handle(), 2, writes, 0, nullptr);
  return set;
}

VkPipeline VkBackend::Pipeline(const PipelineState& state, bool depthAttachment) {
  PipelineKey key{};
  key.state = state;
  key.depthAttachment = depthAttachment;
  if (!depthAttachment) {
    key.state.depthTest = false;
    key.state.depthWrite = false;
  }
  const auto found = pipelines_.find(key);
  if (found != pipelines_.end()) {
    return found->second;
  }

  VkPipelineShaderStageCreateInfo stages[2] = {};
  stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
  stages[0].module = vertexShader_;
  stages[0].pName = "main";
  stages[1] = stages[0];
  stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
  stages[1].module = fragmentShader_;

  const VertexLayout& layout = key.state.layout;
  VkVertexInputBindingDescription binding{0, layout.stride, VK_VERTEX_INPUT_RATE_VERTEX};
  // Absent elements still need an attribute; the shader ignores them (flags).
  const auto offset = [](std::uint32_t value) { return value == kAbsent ? 0u : value; };
  VkVertexInputAttributeDescription attributes[5] = {
      {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
      {1, 0, VK_FORMAT_B8G8R8A8_UNORM, offset(layout.diffuseOffset)},
      {2, 0, VK_FORMAT_B8G8R8A8_UNORM, offset(layout.specularOffset)},
      {3, 0, VK_FORMAT_R32G32_SFLOAT, offset(layout.uv0Offset)},
      {4, 0, VK_FORMAT_R32G32_SFLOAT, layout.uv1Offset != kAbsent ? layout.uv1Offset : offset(layout.uv0Offset)},
  };
  VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  vertexInput.vertexBindingDescriptionCount = 1;
  vertexInput.pVertexBindingDescriptions = &binding;
  vertexInput.vertexAttributeDescriptionCount = 5;
  vertexInput.pVertexAttributeDescriptions = attributes;

  VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  assembly.topology = key.state.topology;

  VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  viewport.viewportCount = 1;
  viewport.scissorCount = 1;

  VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  raster.polygonMode = VK_POLYGON_MODE_FILL;
  raster.cullMode = key.state.cullMode;
  // Screen-space winding as Direct3D sees it (y down): D3DCULL_CW culls
  // triangles that are clockwise on screen. Checked in game: with the opposite
  // front face the ground disappears.
  raster.frontFace = VK_FRONT_FACE_CLOCKWISE;
  raster.lineWidth = 1.0f;

  VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

  VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  depth.depthTestEnable = key.state.depthTest;
  depth.depthWriteEnable = key.state.depthWrite;
  depth.depthCompareOp = key.state.depthTest ? key.state.depthCompare : VK_COMPARE_OP_ALWAYS;

  VkPipelineColorBlendAttachmentState blendAttachment{};
  blendAttachment.blendEnable = key.state.blend;
  blendAttachment.srcColorBlendFactor = key.state.sourceBlend;
  blendAttachment.dstColorBlendFactor = key.state.destinationBlend;
  blendAttachment.colorBlendOp = key.state.blendOp;
  blendAttachment.srcAlphaBlendFactor = key.state.sourceBlend;
  blendAttachment.dstAlphaBlendFactor = key.state.destinationBlend;
  blendAttachment.alphaBlendOp = key.state.blendOp;
  blendAttachment.colorWriteMask = key.state.colorWriteMask;
  VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  blend.attachmentCount = 1;
  blend.pAttachments = &blendAttachment;

  VkDynamicState dynamicStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dynamic.dynamicStateCount = 2;
  dynamic.pDynamicStates = dynamicStates;

  VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
  info.stageCount = 2;
  info.pStages = stages;
  info.pVertexInputState = &vertexInput;
  info.pInputAssemblyState = &assembly;
  info.pViewportState = &viewport;
  info.pRasterizationState = &raster;
  info.pMultisampleState = &multisample;
  info.pDepthStencilState = &depth;
  info.pColorBlendState = &blend;
  info.pDynamicState = &dynamic;
  info.layout = pipelineLayout_;
  info.renderPass = depthAttachment ? colorDepthPass_ : colorPass_;
  VkPipeline pipeline;
  PORT_VK_CHECK(vkCreateGraphicsPipelines(device_->Handle(), pipelineCache_, 1, &info, nullptr, &pipeline));
  pipelines_.emplace(key, pipeline);
  return pipeline;
}

void VkBackend::Draw(const DrawCall& original) {
  if (targetColor_ == nullptr || original.vertexCount == 0) {
    return;
  }
  // Devices without triangle fans (VK_KHR_portability_subset with
  // triangleFans = false): draw the fan as an indexed triangle list.
  // Fan triangle i is (v0, v[i+1], v[i+2]), with the same winding as the fan.
  DrawCall converted;
  if (original.pipeline.topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN && !device_->Features().triangleFans) {
    const std::uint32_t fanVertices = original.indices != nullptr ? original.indexCount : original.vertexCount;
    if (fanVertices < 3 || (original.indices == nullptr && fanVertices > 0x10000)) {
      return;
    }
    converted = original;
    converted.pipeline.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    fanIndices_.clear();
    fanIndices_.reserve(static_cast<std::size_t>(fanVertices - 2) * 3);
    const auto fanIndex = [&](std::uint32_t position) {
      return original.indices != nullptr ? original.indices[position] : static_cast<std::uint16_t>(position);
    };
    for (std::uint32_t position = 1; position + 1 < fanVertices; ++position) {
      fanIndices_.push_back(fanIndex(0));
      fanIndices_.push_back(fanIndex(position));
      fanIndices_.push_back(fanIndex(position + 1));
    }
    converted.indices = fanIndices_.data();
    converted.indexCount = static_cast<std::uint32_t>(fanIndices_.size());
  }
  const DrawCall& draw = converted.indices != nullptr ? converted : original;
  BeginRecording();
  GpuImage* textures[2];
  for (int stage = 0; stage < 2; ++stage) {
    textures[stage] = draw.textures[stage] != nullptr ? draw.textures[stage] : whiteTexture_;
    if (textures[stage]->layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
      EndPass();
      Transition(textures[stage], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
  }
  BeginPass();
  VkCommandBuffer commands = frames_[frameIndex_]->commands;

  const VkPipeline pipeline = Pipeline(draw.pipeline, passDepth_ != nullptr);
  if (pipeline != boundPipeline_) {
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    boundPipeline_ = pipeline;
  }

  const VkDeviceSize vertexBytes = static_cast<VkDeviceSize>(draw.vertexCount) * draw.pipeline.layout.stride;
  Scratch vertices = AllocateScratch(vertexBytes, 16);
  std::memcpy(vertices.data, draw.vertices, vertexBytes);
  vkCmdBindVertexBuffers(commands, 0, 1, &vertices.buffer, &vertices.offset);

  const VkDescriptorSet set = DescriptorSet(textures[0], Sampler(draw.samplers[0]), textures[1], Sampler(draw.samplers[1]));
  vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, 0, 1, &set, 0, nullptr);
  vkCmdPushConstants(commands, pipelineLayout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                     sizeof(FixedFunctionConstants), &draw.constants);

  if (draw.indices != nullptr) {
    Scratch indices = AllocateScratch(static_cast<VkDeviceSize>(draw.indexCount) * 2, 16);
    std::memcpy(indices.data, draw.indices, static_cast<std::size_t>(draw.indexCount) * 2);
    vkCmdBindIndexBuffer(commands, indices.buffer, indices.offset, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexed(commands, draw.indexCount, 1, 0, 0, 0);
  } else {
    vkCmdDraw(commands, draw.vertexCount, 1, 0, 0);
  }
}

// --- presentation -----------------------------------------------------------------------

void VkBackend::RecreateSwapchain() {
  device_->WaitIdle();
  const VkExtent2D desired{targetColor_ != nullptr ? targetColor_->width : 1024u, targetColor_ != nullptr ? targetColor_->height : 768u};
  presentModeGeneration_ = vk::PresentModeGeneration();
  swapchain_->Recreate(desired, vk::PresentModeFor(vsync_));
  for (VkSemaphore semaphore : renderFinished_) {
    vkDestroySemaphore(device_->Handle(), semaphore, nullptr);
  }
  renderFinished_.clear();
  VkSemaphoreCreateInfo info{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  for (std::uint32_t index = 0; index < swapchain_->ImageCount(); ++index) {
    VkSemaphore semaphore;
    PORT_VK_CHECK(vkCreateSemaphore(device_->Handle(), &info, nullptr, &semaphore));
    renderFinished_.push_back(semaphore);
  }
  swapchainDirty_ = false;
}

void VkBackend::DrawFpsOverlay(VkCommandBuffer commands, VkImage swapImage, const GpuImage* backBuffer) {
  if (!vk::FpsOverlayVisible()) {
    return;
  }
  // The copy writes bytes as they are, so only the 8-bit BGRA / RGBA formats
  // ChooseSurfaceFormat prefers are handled; anything else shows no counter.
  const VkFormat format = swapchain_->Format();
  const bool bgra = format == VK_FORMAT_B8G8R8A8_UNORM || format == VK_FORMAT_B8G8R8A8_SRGB;
  const bool rgba = format == VK_FORMAT_R8G8B8A8_UNORM || format == VK_FORMAT_R8G8B8A8_SRGB;
  if (!bgra && !rgba) {
    return;
  }
  // Font pixels: 2 screen pixels per back buffer pixel, so the counter keeps
  // its size against the UI on a HiDPI window (4 on a 2x Retina window).
  const VkExtent2D extent = swapchain_->Extent();
  const std::uint32_t uiScale = backBuffer->height != 0 ? std::max(1u, extent.height / backBuffer->height) : 1u;
  const std::uint32_t scale = 2 * uiScale;
  if (fpsImageValue_ != fpsCounter_.Fps() || fpsImageScale_ != scale) {
    fpsImageValue_ = fpsCounter_.Fps();
    fpsImageScale_ = scale;
    fpsImage_ = vk::DrawOverlayText(vk::FpsText(fpsImageValue_), scale);
  }
  const std::uint32_t margin = 4 * uiScale;
  if (fpsImage_.width + margin > extent.width || fpsImage_.height + margin > extent.height) {
    return;
  }

  const VkDeviceSize size = static_cast<VkDeviceSize>(fpsImage_.pixels.size()) * 4;
  const Scratch scratch = AllocateScratch(size, 4);
  auto* out = static_cast<std::uint8_t*>(scratch.data);
  for (const std::uint32_t pixel : fpsImage_.pixels) {  // 0xAARRGGBB
    const std::uint8_t r = static_cast<std::uint8_t>(pixel >> 16);
    const std::uint8_t g = static_cast<std::uint8_t>(pixel >> 8);
    const std::uint8_t b = static_cast<std::uint8_t>(pixel);
    *out++ = bgra ? b : r;
    *out++ = g;
    *out++ = bgra ? r : b;
    *out++ = 0xFF;
  }

  // The blit and this copy both write the swapchain image.
  VkImageMemoryBarrier afterBlit{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  afterBlit.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  afterBlit.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  afterBlit.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  afterBlit.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  afterBlit.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  afterBlit.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  afterBlit.image = swapImage;
  afterBlit.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &afterBlit);

  VkBufferImageCopy copy{};
  copy.bufferOffset = scratch.offset;
  copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  copy.imageOffset = {static_cast<std::int32_t>(extent.width - fpsImage_.width - margin), static_cast<std::int32_t>(margin), 0};
  copy.imageExtent = {fpsImage_.width, fpsImage_.height, 1};
  vkCmdCopyBufferToImage(commands, scratch.buffer, swapImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
}

void VkBackend::Present(GpuImage* backBuffer) {
  fpsCounter_.Frame(std::chrono::steady_clock::now());
  BeginRecording();
  EndPass();
  Frame& frame = *frames_[frameIndex_];

  std::uint32_t imageIndex = UINT32_MAX;
  if (swapchain_) {
    if (swapchainDirty_ || !swapchain_->IsValid() || renderFinished_.size() != swapchain_->ImageCount() ||
        presentModeGeneration_ != vk::PresentModeGeneration()) {
      RecreateSwapchain();
    }
    if (swapchain_->IsValid()) {
      const VkResult acquired =
          vkAcquireNextImageKHR(device_->Handle(), swapchain_->Handle(), UINT64_MAX, frame.imageAcquired, VK_NULL_HANDLE, &imageIndex);
      if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
        swapchainDirty_ = true;
        imageIndex = UINT32_MAX;
      } else if (acquired == VK_SUBOPTIMAL_KHR) {
        swapchainDirty_ = true;
      } else if (acquired != VK_SUCCESS) {
        throw vk::VulkanError(acquired, "vkAcquireNextImageKHR");
      }
    }
  }

  VkCommandBuffer commands = frame.commands;
  if (imageIndex != UINT32_MAX) {
    const VkImage swapImage = swapchain_->Image(imageIndex);
    Transition(backBuffer, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkImageMemoryBarrier toTransfer{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    toTransfer.srcAccessMask = 0;
    toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    toTransfer.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    toTransfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toTransfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toTransfer.image = swapImage;
    toTransfer.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &toTransfer);
    const VkExtent2D extent = swapchain_->Extent();
    VkImageBlit blit{};
    blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.srcOffsets[1] = {static_cast<std::int32_t>(backBuffer->width), static_cast<std::int32_t>(backBuffer->height), 1};
    blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.dstOffsets[1] = {static_cast<std::int32_t>(extent.width), static_cast<std::int32_t>(extent.height), 1};
    // HiDPI windows are an exact multiple of the back buffer (2x on Retina):
    // nearest keeps the UI's pixel text sharp; other scales are filtered.
    const bool wholeScale = extent.width % backBuffer->width == 0 && extent.height % backBuffer->height == 0 &&
                            extent.width / backBuffer->width == extent.height / backBuffer->height;
    vkCmdBlitImage(commands, backBuffer->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, swapImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                   wholeScale ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
    DrawFpsOverlay(commands, swapImage, backBuffer);
    VkImageMemoryBarrier toPresent = toTransfer;
    toPresent.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    toPresent.dstAccessMask = 0;
    toPresent.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    toPresent.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1,
                         &toPresent);
  }

  PORT_VK_CHECK(vkEndCommandBuffer(commands));
  VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
  if (imageIndex != UINT32_MAX) {
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &frame.imageAcquired;
    submit.pWaitDstStageMask = &waitStage;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &renderFinished_[imageIndex];
  }
  submit.commandBufferCount = 1;
  submit.pCommandBuffers = &commands;
  PORT_VK_CHECK(vkQueueSubmit(device_->GraphicsQueue(), 1, &submit, frame.fence));
  recording_ = false;

  if (imageIndex != UINT32_MAX) {
    VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &renderFinished_[imageIndex];
    const VkSwapchainKHR swapchain = swapchain_->Handle();
    present.swapchainCount = 1;
    present.pSwapchains = &swapchain;
    present.pImageIndices = &imageIndex;
    const VkResult presented = vkQueuePresentKHR(device_->PresentQueue(), &present);
    if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR) {
      swapchainDirty_ = true;
    } else if (presented != VK_SUCCESS) {
      throw vk::VulkanError(presented, "vkQueuePresentKHR");
    }
  }
  frameIndex_ = (frameIndex_ + 1) % kFramesInFlight;
  ++frameNumber_;
}

}  // namespace port::d3d9vk
