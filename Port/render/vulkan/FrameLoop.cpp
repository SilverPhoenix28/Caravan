#include "render/vulkan/FrameLoop.h"

#include "render/vulkan/Swapchain.h"
#include "render/vulkan/VkCommon.h"
#include "render/vulkan/VulkanDevice.h"

namespace port::vk {

FrameLoop::FrameLoop(const VulkanDevice& device, Swapchain& swapchain) : device_(device), swapchain_(swapchain) {
  const VkDevice handle = device_.Handle();
  for (Frame& frame : frames_) {
    VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    poolInfo.queueFamilyIndex = device_.GraphicsFamily();
    PORT_VK_CHECK(vkCreateCommandPool(handle, &poolInfo, nullptr, &frame.commandPool));

    VkCommandBufferAllocateInfo allocateInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    allocateInfo.commandPool = frame.commandPool;
    allocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocateInfo.commandBufferCount = 1;
    PORT_VK_CHECK(vkAllocateCommandBuffers(handle, &allocateInfo, &frame.commandBuffer));

    // Created signalled so the first wait of each frame returns at once.
    VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    PORT_VK_CHECK(vkCreateFence(handle, &fenceInfo, nullptr, &frame.inFlight));

    VkSemaphoreCreateInfo semaphoreInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    PORT_VK_CHECK(vkCreateSemaphore(handle, &semaphoreInfo, nullptr, &frame.imageAcquired));
  }
}

FrameLoop::~FrameLoop() {
  const VkDevice handle = device_.Handle();
  vkDeviceWaitIdle(handle);
  DestroySwapchainResources();
  if (renderPass_ != VK_NULL_HANDLE) {
    vkDestroyRenderPass(handle, renderPass_, nullptr);
  }
  for (Frame& frame : frames_) {
    vkDestroySemaphore(handle, frame.imageAcquired, nullptr);
    vkDestroyFence(handle, frame.inFlight, nullptr);
    vkDestroyCommandPool(handle, frame.commandPool, nullptr);
  }
}

void FrameLoop::WaitIdle() {
  std::array<VkFence, kFramesInFlight> fences{};
  for (std::uint32_t index = 0; index < kFramesInFlight; ++index) {
    fences[index] = frames_[index].inFlight;
  }
  PORT_VK_CHECK(vkWaitForFences(device_.Handle(), kFramesInFlight, fences.data(), VK_TRUE, UINT64_MAX));
  // Presentation may still use the swapchain images; a recreate must not race it.
  PORT_VK_CHECK(vkQueueWaitIdle(device_.PresentQueue()));
}

void FrameLoop::DestroySwapchainResources() {
  const VkDevice handle = device_.Handle();
  for (VkFramebuffer framebuffer : framebuffers_) {
    vkDestroyFramebuffer(handle, framebuffer, nullptr);
  }
  framebuffers_.clear();
  for (VkSemaphore semaphore : renderFinished_) {
    vkDestroySemaphore(handle, semaphore, nullptr);
  }
  renderFinished_.clear();
}

void FrameLoop::SyncWithSwapchain() {
  if (swapchainGeneration_ == swapchain_.Generation()) {
    return;
  }
  const VkDevice handle = device_.Handle();
  DestroySwapchainResources();

  // The format can change across recreations (e.g. moving to another monitor).
  if (renderPass_ == VK_NULL_HANDLE || renderPassFormat_ != swapchain_.Format()) {
    if (renderPass_ != VK_NULL_HANDLE) {
      vkDestroyRenderPass(handle, renderPass_, nullptr);
    }

    VkAttachmentDescription color{};
    color.format = swapchain_.Format();
    color.samples = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    color.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentReference colorReference{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorReference;

    // The layout transition must wait for the acquire semaphore, which is
    // waited on at COLOR_ATTACHMENT_OUTPUT.
    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.srcAccessMask = 0;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo renderPassInfo{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    renderPassInfo.attachmentCount = 1;
    renderPassInfo.pAttachments = &color;
    renderPassInfo.subpassCount = 1;
    renderPassInfo.pSubpasses = &subpass;
    renderPassInfo.dependencyCount = 1;
    renderPassInfo.pDependencies = &dependency;
    PORT_VK_CHECK(vkCreateRenderPass(handle, &renderPassInfo, nullptr, &renderPass_));
    renderPassFormat_ = swapchain_.Format();
  }

  const VkExtent2D extent = swapchain_.Extent();
  for (std::uint32_t image = 0; image < swapchain_.ImageCount(); ++image) {
    const VkImageView view = swapchain_.ImageView(image);
    VkFramebufferCreateInfo framebufferInfo{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    framebufferInfo.renderPass = renderPass_;
    framebufferInfo.attachmentCount = 1;
    framebufferInfo.pAttachments = &view;
    framebufferInfo.width = extent.width;
    framebufferInfo.height = extent.height;
    framebufferInfo.layers = 1;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    PORT_VK_CHECK(vkCreateFramebuffer(handle, &framebufferInfo, nullptr, &framebuffer));
    framebuffers_.push_back(framebuffer);

    VkSemaphoreCreateInfo semaphoreInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkSemaphore semaphore = VK_NULL_HANDLE;
    PORT_VK_CHECK(vkCreateSemaphore(handle, &semaphoreInfo, nullptr, &semaphore));
    renderFinished_.push_back(semaphore);
  }

  swapchainGeneration_ = swapchain_.Generation();
}

FrameLoop::Status FrameLoop::DrawClearFrame(const float rgba[4]) {
  if (!swapchain_.IsValid()) {
    return Status::Skipped;
  }
  SyncWithSwapchain();

  const VkDevice handle = device_.Handle();
  Frame& frame = frames_[frameIndex_];
  PORT_VK_CHECK(vkWaitForFences(handle, 1, &frame.inFlight, VK_TRUE, UINT64_MAX));

  std::uint32_t imageIndex = 0;
  const VkResult acquired =
      vkAcquireNextImageKHR(handle, swapchain_.Handle(), UINT64_MAX, frame.imageAcquired, VK_NULL_HANDLE, &imageIndex);
  if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
    // Nothing was signalled; the fence stays signalled for the next attempt.
    return Status::SwapchainOutOfDate;
  }
  if (acquired != VK_SUCCESS && acquired != VK_SUBOPTIMAL_KHR) {
    PORT_VK_CHECK(acquired);
  }
  // Reset only once we know we will submit, otherwise the next wait deadlocks.
  PORT_VK_CHECK(vkResetFences(handle, 1, &frame.inFlight));

  PORT_VK_CHECK(vkResetCommandPool(handle, frame.commandPool, 0));
  VkCommandBufferBeginInfo beginInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  PORT_VK_CHECK(vkBeginCommandBuffer(frame.commandBuffer, &beginInfo));

  VkClearValue clear{};
  clear.color = {{rgba[0], rgba[1], rgba[2], rgba[3]}};
  VkRenderPassBeginInfo passInfo{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
  passInfo.renderPass = renderPass_;
  passInfo.framebuffer = framebuffers_[imageIndex];
  passInfo.renderArea = {{0, 0}, swapchain_.Extent()};
  passInfo.clearValueCount = 1;
  passInfo.pClearValues = &clear;
  vkCmdBeginRenderPass(frame.commandBuffer, &passInfo, VK_SUBPASS_CONTENTS_INLINE);
  vkCmdEndRenderPass(frame.commandBuffer);
  PORT_VK_CHECK(vkEndCommandBuffer(frame.commandBuffer));

  const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.waitSemaphoreCount = 1;
  submit.pWaitSemaphores = &frame.imageAcquired;
  submit.pWaitDstStageMask = &waitStage;
  submit.commandBufferCount = 1;
  submit.pCommandBuffers = &frame.commandBuffer;
  submit.signalSemaphoreCount = 1;
  submit.pSignalSemaphores = &renderFinished_[imageIndex];
  PORT_VK_CHECK(vkQueueSubmit(device_.GraphicsQueue(), 1, &submit, frame.inFlight));

  const VkSwapchainKHR swapchain = swapchain_.Handle();
  VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
  present.waitSemaphoreCount = 1;
  present.pWaitSemaphores = &renderFinished_[imageIndex];
  present.swapchainCount = 1;
  present.pSwapchains = &swapchain;
  present.pImageIndices = &imageIndex;
  const VkResult presented = vkQueuePresentKHR(device_.PresentQueue(), &present);

  frameIndex_ = (frameIndex_ + 1) % kFramesInFlight;
  ++frameNumber_;

  if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR || acquired == VK_SUBOPTIMAL_KHR) {
    return Status::SwapchainOutOfDate;
  }
  PORT_VK_CHECK(presented);
  return Status::Presented;
}

}  // namespace port::vk
