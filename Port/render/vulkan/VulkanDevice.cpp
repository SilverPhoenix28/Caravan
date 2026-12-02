// VK_KHR_portability_subset (MoltenVK) is a provisional extension: its
// feature struct is only declared with the beta extensions enabled. Defined
// before any Vulkan header (VulkanDevice.h includes volk.h).
#define VK_ENABLE_BETA_EXTENSIONS 1
#include "render/vulkan/VulkanDevice.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include "platform/Log.h"
#include "render/vulkan/VkCommon.h"
#include "render/vulkan/VulkanInstance.h"

namespace port::vk {
namespace {

std::vector<VkExtensionProperties> DeviceExtensions(VkPhysicalDevice device) {
  std::uint32_t count = 0;
  vkEnumerateDeviceExtensionProperties(device, nullptr, &count, nullptr);
  std::vector<VkExtensionProperties> extensions(count);
  vkEnumerateDeviceExtensionProperties(device, nullptr, &count, extensions.data());
  return extensions;
}

bool HasExtension(const std::vector<VkExtensionProperties>& available, std::string_view name) {
  return std::any_of(available.begin(), available.end(),
                     [&](const VkExtensionProperties& extension) { return name == extension.extensionName; });
}

int TypeScore(VkPhysicalDeviceType type) {
  switch (type) {
  case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
    return 1000;
  case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
    return 500;
  case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
    return 200;
  case VK_PHYSICAL_DEVICE_TYPE_CPU:
    return 100;
  default:
    return 50;
  }
}

std::optional<std::uint32_t> PreferredIndexFromEnvironment() {
  const char* value = std::getenv("RODECOMP_VK_DEVICE");
  if (value == nullptr || value[0] == '\0') {
    return std::nullopt;
  }
  char* end = nullptr;
  const unsigned long index = std::strtoul(value, &end, 10);
  if (end == value || *end != '\0') {
    PORT_LOG_WARN("Ignoring RODECOMP_VK_DEVICE='%s' (expected a device index)", value);
    return std::nullopt;
  }
  return static_cast<std::uint32_t>(index);
}

PhysicalDeviceInfo Describe(VkPhysicalDevice device, std::uint32_t index, VkSurfaceKHR surface) {
  PhysicalDeviceInfo info;
  info.handle = device;
  info.index = index;

  VkPhysicalDeviceProperties properties{};
  vkGetPhysicalDeviceProperties(device, &properties);
  info.name = properties.deviceName;
  info.type = properties.deviceType;
  info.apiVersion = properties.apiVersion;

  if (properties.apiVersion < VK_API_VERSION_1_2) {
    info.unusableReason = "Vulkan 1.2 not supported by the driver";
    return info;
  }

  // Driver name and UUID are core in 1.2 / 1.1. The UUID is what rosetup
  // stores (VK_DEVICE_UUID) to find the same GPU again.
  VkPhysicalDeviceDriverProperties driver{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
  VkPhysicalDeviceIDProperties ids{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
  ids.pNext = &driver;
  VkPhysicalDeviceProperties2 properties2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
  properties2.pNext = &ids;
  vkGetPhysicalDeviceProperties2(device, &properties2);
  info.driverName = driver.driverName;
  std::memcpy(info.deviceUuid, ids.deviceUUID, VK_UUID_SIZE);

  std::uint32_t familyCount = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(device, &familyCount, nullptr);
  std::vector<VkQueueFamilyProperties> families(familyCount);
  vkGetPhysicalDeviceQueueFamilyProperties(device, &familyCount, families.data());

  for (std::uint32_t family = 0; family < familyCount; ++family) {
    const bool graphics = (families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
    VkBool32 present = VK_FALSE;
    if (surface != VK_NULL_HANDLE) {
      vkGetPhysicalDeviceSurfaceSupportKHR(device, family, surface, &present);
    }
    // Prefer one family that does both, which avoids queue ownership transfers.
    if (graphics && (surface == VK_NULL_HANDLE || present == VK_TRUE)) {
      info.graphicsFamily = family;
      info.presentFamily = surface != VK_NULL_HANDLE ? family : UINT32_MAX;
      break;
    }
    if (graphics && info.graphicsFamily == UINT32_MAX) {
      info.graphicsFamily = family;
    }
    if (present == VK_TRUE && info.presentFamily == UINT32_MAX) {
      info.presentFamily = family;
    }
  }

  if (info.graphicsFamily == UINT32_MAX) {
    info.unusableReason = "no graphics queue";
    return info;
  }
  if (surface != VK_NULL_HANDLE) {
    if (info.presentFamily == UINT32_MAX) {
      info.unusableReason = "cannot present to the window";
      return info;
    }
    if (!HasExtension(DeviceExtensions(device), VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
      info.unusableReason = "VK_KHR_swapchain not supported";
      return info;
    }
  }

  info.score = TypeScore(info.type) + (properties.apiVersion >= VK_API_VERSION_1_3 ? 10 : 0);
  return info;
}

}  // namespace

const char* DeviceTypeName(VkPhysicalDeviceType type) {
  switch (type) {
  case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
    return "discrete";
  case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
    return "integrated";
  case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
    return "virtual";
  case VK_PHYSICAL_DEVICE_TYPE_CPU:
    return "cpu";
  default:
    return "other";
  }
}

std::vector<PhysicalDeviceInfo> EnumeratePhysicalDevices(VkInstance instance, VkSurfaceKHR surface) {
  std::uint32_t count = 0;
  PORT_VK_CHECK(vkEnumeratePhysicalDevices(instance, &count, nullptr));
  std::vector<VkPhysicalDevice> devices(count);
  PORT_VK_CHECK(vkEnumeratePhysicalDevices(instance, &count, devices.data()));

  std::vector<PhysicalDeviceInfo> infos;
  infos.reserve(count);
  for (std::uint32_t index = 0; index < count; ++index) {
    infos.push_back(Describe(devices[index], index, surface));
  }
  return infos;
}

VulkanDevice::VulkanDevice(const VulkanInstance& instance, VkSurfaceKHR surface, std::optional<std::uint32_t> preferredIndex) {
  if (!preferredIndex) {
    preferredIndex = PreferredIndexFromEnvironment();
  }

  const std::vector<PhysicalDeviceInfo> devices = EnumeratePhysicalDevices(instance.Handle(), surface);
  const PhysicalDeviceInfo* chosen = nullptr;
  for (const PhysicalDeviceInfo& device : devices) {
    PORT_LOG_INFO("GPU %u: %s (%s, %s, Vulkan %u.%u)%s%s", device.index, device.name.c_str(), DeviceTypeName(device.type),
                  device.driverName.empty() ? "?" : device.driverName.c_str(), VK_API_VERSION_MAJOR(device.apiVersion),
                  VK_API_VERSION_MINOR(device.apiVersion), device.unusableReason.empty() ? "" : " - unusable: ",
                  device.unusableReason.c_str());
    if (!device.unusableReason.empty()) {
      continue;
    }
    if (preferredIndex && device.index == *preferredIndex) {
      chosen = &device;
      break;
    }
    if (chosen == nullptr || device.score > chosen->score) {
      chosen = &device;
    }
  }
  if (chosen == nullptr) {
    throw VulkanError(VK_ERROR_INCOMPATIBLE_DRIVER, "No usable Vulkan 1.2 GPU found");
  }
  if (preferredIndex && chosen->index != *preferredIndex) {
    PORT_LOG_WARN("Requested GPU %u is not usable, using GPU %u", *preferredIndex, chosen->index);
  }
  info_ = *chosen;

  vkGetPhysicalDeviceProperties(info_.handle, &properties_);
  vkGetPhysicalDeviceMemoryProperties(info_.handle, &memoryProperties_);
  apiVersion_ = std::min(instance.ApiVersion(), properties_.apiVersion);

  const std::vector<VkExtensionProperties> available = DeviceExtensions(info_.handle);
  std::vector<const char*> extensions;
  if (surface != VK_NULL_HANDLE) {
    extensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
  }
  // Optional features. Everything chained into `enable` is switched on.
  void* enable = nullptr;

  // The spec requires enabling this whenever the device exposes it. Its
  // features (triangle fans, ...) must be enabled too before they are used, so
  // everything the device supports is requested.
  VkPhysicalDevicePortabilitySubsetFeaturesKHR enablePortability{
      VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PORTABILITY_SUBSET_FEATURES_KHR};
  if (HasExtension(available, VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME)) {
    extensions.push_back(VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME);
    features_.portabilitySubset = true;
    VkPhysicalDeviceFeatures2 query{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    query.pNext = &enablePortability;
    vkGetPhysicalDeviceFeatures2(info_.handle, &query);
    enablePortability.pNext = enable;
    enable = &enablePortability;
    features_.triangleFans = enablePortability.triangleFans == VK_TRUE;
  }
  VkPhysicalDeviceVulkan13Features enable13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
  VkPhysicalDeviceDynamicRenderingFeaturesKHR enableDynamicRendering{
      VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES_KHR};
  VkPhysicalDeviceSynchronization2FeaturesKHR enableSync2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES_KHR};
  VkPhysicalDeviceExtendedDynamicStateFeaturesEXT enableEds{
      VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_FEATURES_EXT};

  if (apiVersion_ >= VK_API_VERSION_1_3) {
    VkPhysicalDeviceVulkan13Features supported13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceFeatures2 query{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    query.pNext = &supported13;
    vkGetPhysicalDeviceFeatures2(info_.handle, &query);

    enable13.dynamicRendering = supported13.dynamicRendering;
    enable13.synchronization2 = supported13.synchronization2;
    enable13.pNext = enable;
    enable = &enable13;
    features_.dynamicRendering = supported13.dynamicRendering == VK_TRUE;
    features_.synchronization2 = supported13.synchronization2 == VK_TRUE;
    // The extended dynamic state commands are core in 1.3, with no feature bit.
    features_.extendedDynamicState = true;
  } else {
    VkPhysicalDeviceDynamicRenderingFeaturesKHR supportedDynamicRendering{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES_KHR};
    VkPhysicalDeviceSynchronization2FeaturesKHR supportedSync2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES_KHR};
    VkPhysicalDeviceExtendedDynamicStateFeaturesEXT supportedEds{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_FEATURES_EXT};
    supportedDynamicRendering.pNext = &supportedSync2;
    supportedSync2.pNext = &supportedEds;
    VkPhysicalDeviceFeatures2 query{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    query.pNext = &supportedDynamicRendering;
    vkGetPhysicalDeviceFeatures2(info_.handle, &query);

    if (HasExtension(available, VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME) && supportedDynamicRendering.dynamicRendering) {
      extensions.push_back(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);
      enableDynamicRendering.dynamicRendering = VK_TRUE;
      enableDynamicRendering.pNext = enable;
      enable = &enableDynamicRendering;
      features_.dynamicRendering = true;
    }
    if (HasExtension(available, VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME) && supportedSync2.synchronization2) {
      extensions.push_back(VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME);
      enableSync2.synchronization2 = VK_TRUE;
      enableSync2.pNext = enable;
      enable = &enableSync2;
      features_.synchronization2 = true;
    }
    if (HasExtension(available, VK_EXT_EXTENDED_DYNAMIC_STATE_EXTENSION_NAME) && supportedEds.extendedDynamicState) {
      extensions.push_back(VK_EXT_EXTENDED_DYNAMIC_STATE_EXTENSION_NAME);
      enableEds.extendedDynamicState = VK_TRUE;
      enableEds.pNext = enable;
      enable = &enableEds;
      features_.extendedDynamicState = true;
    }
  }

  const float priority = 1.0f;
  VkDeviceQueueCreateInfo queues[2]{};
  std::uint32_t queueCount = 0;
  queues[queueCount++] = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, info_.graphicsFamily, 1, &priority};
  if (info_.presentFamily != UINT32_MAX && info_.presentFamily != info_.graphicsFamily) {
    queues[queueCount++] = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, info_.presentFamily, 1, &priority};
  }

  VkDeviceCreateInfo createInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  createInfo.pNext = enable;
  createInfo.queueCreateInfoCount = queueCount;
  createInfo.pQueueCreateInfos = queues;
  createInfo.enabledExtensionCount = static_cast<std::uint32_t>(extensions.size());
  createInfo.ppEnabledExtensionNames = extensions.data();
  PORT_VK_CHECK(vkCreateDevice(info_.handle, &createInfo, nullptr, &device_));

  // Single device: load device-level entry points straight into volk's globals.
  volkLoadDevice(device_);

  vkGetDeviceQueue(device_, info_.graphicsFamily, 0, &graphicsQueue_);
  presentQueue_ = graphicsQueue_;
  if (info_.presentFamily != UINT32_MAX && info_.presentFamily != info_.graphicsFamily) {
    vkGetDeviceQueue(device_, info_.presentFamily, 0, &presentQueue_);
  }

  PORT_LOG_INFO("Using GPU %u: %s, Vulkan %u.%u; dynamic rendering %s, synchronization2 %s, extended dynamic state %s%s",
                info_.index, info_.name.c_str(), VK_API_VERSION_MAJOR(apiVersion_), VK_API_VERSION_MINOR(apiVersion_),
                features_.dynamicRendering ? "yes" : "no", features_.synchronization2 ? "yes" : "no",
                features_.extendedDynamicState ? "yes" : "no",
                features_.portabilitySubset ? (features_.triangleFans ? ", portability subset" : ", portability subset without triangle fans") : "");
}

VulkanDevice::~VulkanDevice() {
  if (device_ != VK_NULL_HANDLE) {
    vkDeviceWaitIdle(device_);
    vkDestroyDevice(device_, nullptr);
  }
}

std::uint32_t VulkanDevice::FindMemoryType(std::uint32_t typeBits, VkMemoryPropertyFlags properties) const {
  for (std::uint32_t index = 0; index < memoryProperties_.memoryTypeCount; ++index) {
    if ((typeBits & (1u << index)) != 0 && (memoryProperties_.memoryTypes[index].propertyFlags & properties) == properties) {
      return index;
    }
  }
  throw VulkanError(VK_ERROR_FEATURE_NOT_PRESENT, "No suitable Vulkan memory type");
}

void VulkanDevice::WaitIdle() const {
  PORT_VK_CHECK(vkDeviceWaitIdle(device_));
}

}  // namespace port::vk
