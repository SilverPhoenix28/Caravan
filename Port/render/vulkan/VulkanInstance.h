// VkInstance + optional validation layer and debug messenger.
//
// Validation is turned on with RODECOMP_VK_VALIDATION=1 (or the config flag).
// Every validation error is counted; the smoke tests fail if the count is not
// zero when the process exits.
#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

#include <volk.h>

namespace port::vk {

struct InstanceConfig {
  const char* applicationName = "rodecomp";
  // Extensions the window system needs (from SDL). Empty for headless use.
  std::vector<const char*> requiredExtensions;
  bool validation = false;
  // Loader entry point to use (SDL's), or null to let volk open the loader.
  PFN_vkGetInstanceProcAddr loader = nullptr;
};

// True when RODECOMP_VK_VALIDATION is set to anything except "0".
bool ValidationRequestedByEnvironment();

class VulkanInstance {
 public:
  // Throws VulkanError when no usable Vulkan 1.2 loader is available.
  explicit VulkanInstance(const InstanceConfig& config);
  ~VulkanInstance();

  VulkanInstance(const VulkanInstance&) = delete;
  VulkanInstance& operator=(const VulkanInstance&) = delete;

  VkInstance Handle() const { return instance_; }
  // The API version the instance was created with (1.2 or 1.3).
  std::uint32_t ApiVersion() const { return apiVersion_; }
  bool ValidationEnabled() const { return validationEnabled_; }
  bool DebugUtilsEnabled() const { return debugUtilsEnabled_; }
  std::uint32_t ValidationErrorCount() const { return validationErrors_.load(); }
  std::uint32_t ValidationWarningCount() const { return validationWarnings_.load(); }

 private:
  static VKAPI_ATTR VkBool32 VKAPI_CALL DebugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                                      VkDebugUtilsMessageTypeFlagsEXT types,
                                                      const VkDebugUtilsMessengerCallbackDataEXT* data,
                                                      void* userData);

  VkInstance instance_ = VK_NULL_HANDLE;
  VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
  std::uint32_t apiVersion_ = 0;
  bool validationEnabled_ = false;
  bool debugUtilsEnabled_ = false;
  std::atomic<std::uint32_t> validationErrors_{0};
  std::atomic<std::uint32_t> validationWarnings_{0};
};

}  // namespace port::vk
