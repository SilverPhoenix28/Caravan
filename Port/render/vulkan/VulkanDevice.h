// Physical device selection and the logical VkDevice.
//
// Baseline is Vulkan 1.2. The optional features the renderer will build on
// (dynamic rendering, synchronization2, extended dynamic state) are enabled
// from Vulkan 1.3 core or from their extensions when present, and reported in
// DeviceFeatures so later code can choose a fallback path.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <volk.h>

namespace port::vk {

class VulkanInstance;

struct DeviceFeatures {
  bool dynamicRendering = false;
  bool synchronization2 = false;
  bool extendedDynamicState = false;
  // VK_KHR_portability_subset (MoltenVK): some D3D-style features may be missing.
  bool portabilitySubset = false;
  // VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN is usable. Always true without the
  // portability subset; with it, only when the device reports the feature
  // (MoltenVK emulates fans; other layered drivers may not). When false the
  // D3D9 backend rewrites fans as triangle lists (VkBackend::Draw).
  bool triangleFans = true;
};

// One entry per physical device, for the device picker (and rosetup later).
struct PhysicalDeviceInfo {
  VkPhysicalDevice handle = VK_NULL_HANDLE;
  std::uint32_t index = 0;
  std::string name;
  std::string driverName;
  VkPhysicalDeviceType type = VK_PHYSICAL_DEVICE_TYPE_OTHER;
  std::uint32_t apiVersion = 0;
  std::uint8_t deviceUuid[VK_UUID_SIZE] = {};
  std::uint32_t graphicsFamily = UINT32_MAX;
  std::uint32_t presentFamily = UINT32_MAX;
  // Why the device cannot be used, empty when it can.
  std::string unusableReason;
  int score = 0;
};

const char* DeviceTypeName(VkPhysicalDeviceType type);

// Lists every device. With a surface, a device also needs a queue family that
// can present to it and VK_KHR_swapchain.
std::vector<PhysicalDeviceInfo> EnumeratePhysicalDevices(VkInstance instance, VkSurfaceKHR surface);

class VulkanDevice {
 public:
  // Picks the best usable device, or the one at `preferredIndex` (also read
  // from RODECOMP_VK_DEVICE) if it is usable. Throws VulkanError if none is.
  VulkanDevice(const VulkanInstance& instance, VkSurfaceKHR surface, std::optional<std::uint32_t> preferredIndex = {});
  ~VulkanDevice();

  VulkanDevice(const VulkanDevice&) = delete;
  VulkanDevice& operator=(const VulkanDevice&) = delete;

  VkPhysicalDevice Physical() const { return info_.handle; }
  VkDevice Handle() const { return device_; }
  const PhysicalDeviceInfo& Info() const { return info_; }
  const DeviceFeatures& Features() const { return features_; }
  const VkPhysicalDeviceProperties& Properties() const { return properties_; }
  // min(instance version, device version): what we may actually use.
  std::uint32_t ApiVersion() const { return apiVersion_; }

  VkQueue GraphicsQueue() const { return graphicsQueue_; }
  VkQueue PresentQueue() const { return presentQueue_; }
  std::uint32_t GraphicsFamily() const { return info_.graphicsFamily; }
  std::uint32_t PresentFamily() const { return info_.presentFamily; }

  // Index of a memory type in `typeBits` with all of `properties`. Throws if none.
  std::uint32_t FindMemoryType(std::uint32_t typeBits, VkMemoryPropertyFlags properties) const;

  void WaitIdle() const;

 private:
  PhysicalDeviceInfo info_;
  DeviceFeatures features_;
  VkPhysicalDeviceProperties properties_{};
  VkPhysicalDeviceMemoryProperties memoryProperties_{};
  std::uint32_t apiVersion_ = 0;
  VkDevice device_ = VK_NULL_HANDLE;
  VkQueue graphicsQueue_ = VK_NULL_HANDLE;
  VkQueue presentQueue_ = VK_NULL_HANDLE;
};

}  // namespace port::vk
