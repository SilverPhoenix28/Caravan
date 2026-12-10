# Vulkan backend. Phase 1: instance, device, swapchain and a clearing frame loop.
# The client renders through the port's Direct3D 9 on Vulkan (../d3d9), which
# builds on the instance / device / swapchain classes here.
add_library(port_vulkan STATIC
  FrameLoop.cpp
  FrameLoop.h
  FpsOverlay.cpp
  FpsOverlay.h
  Swapchain.cpp
  Swapchain.h
  VkCommon.cpp
  VkCommon.h
  VulkanDevice.cpp
  VulkanDevice.h
  VulkanInstance.cpp
  VulkanInstance.h
)
add_library(port::vulkan ALIAS port_vulkan)

target_link_libraries(port_vulkan PUBLIC port::platform port::volk rodecomp_port_options)
