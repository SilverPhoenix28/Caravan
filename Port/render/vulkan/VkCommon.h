// Shared helpers for the Vulkan backend: error checking and result names.
#pragma once

#include <stdexcept>

#include <volk.h>

namespace port::vk {

const char* ResultName(VkResult result);

// Thrown by PORT_VK_CHECK. Carries the failing VkResult so callers can tell
// "no Vulkan here" (VK_ERROR_INITIALIZATION_FAILED, VK_ERROR_INCOMPATIBLE_DRIVER)
// apart from real bugs.
class VulkanError : public std::runtime_error {
 public:
  VulkanError(VkResult result, const char* expression, const char* file, int line);
  VulkanError(VkResult result, const char* message);

  VkResult Result() const { return result_; }

 private:
  VkResult result_;
};

}  // namespace port::vk

#define PORT_VK_CHECK(expression)                                               \
  do {                                                                          \
    const VkResult port_vk_result_ = (expression);                              \
    if (port_vk_result_ != VK_SUCCESS) {                                        \
      throw ::port::vk::VulkanError(port_vk_result_, #expression, __FILE__, __LINE__); \
    }                                                                           \
  } while (0)
