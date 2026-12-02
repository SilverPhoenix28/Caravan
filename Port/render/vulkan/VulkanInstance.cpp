#include "render/vulkan/VulkanInstance.h"

#if defined(__APPLE__)
#include <dlfcn.h>
#endif

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>

#include "platform/Log.h"
#include "platform/VulkanLibrary.h"
#include "render/vulkan/VkCommon.h"

namespace port::vk {
namespace {

constexpr const char* kValidationLayer = "VK_LAYER_KHRONOS_validation";

// volk keeps the loader in globals, so it is initialised once per process.
void InitializeLoader(PFN_vkGetInstanceProcAddr loader) {
  static bool initialized = false;
  if (initialized) {
    return;
  }
#if defined(__APPLE__)
  if (loader == nullptr) {
    // macOS: the library SDL was pointed at (platform/VulkanLibrary.h).
    if (const char* path = port::VulkanLibraryPath(); path != nullptr) {
      if (void* library = dlopen(path, RTLD_NOW | RTLD_LOCAL); library != nullptr) {
        loader = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(library, "vkGetInstanceProcAddr"));
      }
    }
  }
#endif
  if (loader != nullptr) {
    volkInitializeCustom(loader);
  } else if (volkInitialize() != VK_SUCCESS) {
    throw VulkanError(VK_ERROR_INITIALIZATION_FAILED, "Vulkan loader (vulkan-1.dll / libvulkan.so.1 / libvulkan.1.dylib) not found");
  }
  initialized = true;
}

bool HasExtension(const std::vector<VkExtensionProperties>& available, std::string_view name) {
  return std::any_of(available.begin(), available.end(),
                     [&](const VkExtensionProperties& extension) { return name == extension.extensionName; });
}

bool HasLayer(std::string_view name) {
  std::uint32_t count = 0;
  vkEnumerateInstanceLayerProperties(&count, nullptr);
  std::vector<VkLayerProperties> layers(count);
  vkEnumerateInstanceLayerProperties(&count, layers.data());
  return std::any_of(layers.begin(), layers.end(), [&](const VkLayerProperties& layer) { return name == layer.layerName; });
}

}  // namespace

bool ValidationRequestedByEnvironment() {
  const char* value = std::getenv("RODECOMP_VK_VALIDATION");
  return value != nullptr && value[0] != '\0' && std::strcmp(value, "0") != 0;
}

VulkanInstance::VulkanInstance(const InstanceConfig& config) {
  InitializeLoader(config.loader);

  // vkEnumerateInstanceVersion is missing on 1.0 loaders.
  std::uint32_t loaderVersion = VK_API_VERSION_1_0;
  if (vkEnumerateInstanceVersion != nullptr) {
    vkEnumerateInstanceVersion(&loaderVersion);
  }
  if (loaderVersion < VK_API_VERSION_1_2) {
    throw VulkanError(VK_ERROR_INCOMPATIBLE_DRIVER, "Vulkan 1.2 or newer is required");
  }
  // Ask for 1.3 when the loader has it, so 1.3 devices expose their core
  // features (dynamic rendering, synchronization2, extended dynamic state).
  apiVersion_ = loaderVersion >= VK_API_VERSION_1_3 ? VK_API_VERSION_1_3 : VK_API_VERSION_1_2;

  std::uint32_t extensionCount = 0;
  vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, nullptr);
  std::vector<VkExtensionProperties> available(extensionCount);
  vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, available.data());

  std::vector<const char*> extensions = config.requiredExtensions;
  for (const char* name : extensions) {
    if (!HasExtension(available, name)) {
      throw VulkanError(VK_ERROR_EXTENSION_NOT_PRESENT, (std::string("Missing instance extension ") + name).c_str());
    }
  }

  VkInstanceCreateFlags flags = 0;
  // MoltenVK and other non-conformant drivers are only listed with this.
  if (HasExtension(available, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME)) {
    extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
    flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
  }

  std::vector<const char*> layers;
  if (config.validation) {
    if (HasLayer(kValidationLayer)) {
      layers.push_back(kValidationLayer);
      validationEnabled_ = true;
    } else {
      PORT_LOG_WARN("Validation requested but %s is not installed", kValidationLayer);
    }
  }
  if (HasExtension(available, VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) {
    // Debug utils also gives object names and queue labels for capture tools.
    extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    debugUtilsEnabled_ = true;
  }

  VkApplicationInfo application{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  application.pApplicationName = config.applicationName;
  application.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
  application.pEngineName = "rodecomp-port";
  application.engineVersion = VK_MAKE_VERSION(0, 1, 0);
  application.apiVersion = apiVersion_;

  VkDebugUtilsMessengerCreateInfoEXT messengerInfo{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
  messengerInfo.messageSeverity =
      VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
  messengerInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                              VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
  messengerInfo.pfnUserCallback = &VulkanInstance::DebugCallback;
  messengerInfo.pUserData = this;

  VkInstanceCreateInfo createInfo{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  createInfo.flags = flags;
  createInfo.pApplicationInfo = &application;
  createInfo.enabledLayerCount = static_cast<std::uint32_t>(layers.size());
  createInfo.ppEnabledLayerNames = layers.data();
  createInfo.enabledExtensionCount = static_cast<std::uint32_t>(extensions.size());
  createInfo.ppEnabledExtensionNames = extensions.data();
  // Chained so that messages from vkCreateInstance/vkDestroyInstance are caught too.
  if (validationEnabled_ && debugUtilsEnabled_) {
    createInfo.pNext = &messengerInfo;
  }

  PORT_VK_CHECK(vkCreateInstance(&createInfo, nullptr, &instance_));
  volkLoadInstanceOnly(instance_);

  if (validationEnabled_ && debugUtilsEnabled_) {
    PORT_VK_CHECK(vkCreateDebugUtilsMessengerEXT(instance_, &messengerInfo, nullptr, &messenger_));
  }

  PORT_LOG_INFO("Vulkan instance %u.%u (loader %u.%u.%u), validation %s", VK_API_VERSION_MAJOR(apiVersion_),
                VK_API_VERSION_MINOR(apiVersion_), VK_API_VERSION_MAJOR(loaderVersion), VK_API_VERSION_MINOR(loaderVersion),
                VK_API_VERSION_PATCH(loaderVersion), validationEnabled_ ? "on" : "off");
}

VulkanInstance::~VulkanInstance() {
  if (messenger_ != VK_NULL_HANDLE) {
    vkDestroyDebugUtilsMessengerEXT(instance_, messenger_, nullptr);
  }
  if (instance_ != VK_NULL_HANDLE) {
    vkDestroyInstance(instance_, nullptr);
  }
  if (validationEnabled_) {
    PORT_LOG_INFO("Validation summary: %u error(s), %u warning(s)", validationErrors_.load(), validationWarnings_.load());
  }
}

VKAPI_ATTR VkBool32 VKAPI_CALL VulkanInstance::DebugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                                            VkDebugUtilsMessageTypeFlagsEXT /*types*/,
                                                            const VkDebugUtilsMessengerCallbackDataEXT* data,
                                                            void* userData) {
  auto* self = static_cast<VulkanInstance*>(userData);
  const char* id = data->pMessageIdName != nullptr ? data->pMessageIdName : "-";
  // MoltenVK reports this for every pipeline: Metal always restarts strips at
  // index 0xFFFF. Direct3D 9 has no primitive restart, but the client's 16-bit
  // indices address at most 65535 vertices of a user-pointer draw, so 0xFFFF
  // never occurs in a strip. A known limitation, logged once, not counted.
  if (data->pMessage != nullptr && std::strstr(data->pMessage, "does not support disabling primitive restart") != nullptr) {
    static std::atomic<bool> reported{false};
    if (!reported.exchange(true)) {
      PORT_LOG_INFO("[vulkan] %s (MoltenVK; harmless for the client's draws)", data->pMessage);
    }
    return VK_FALSE;
  }
  if ((severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) != 0) {
    self->validationErrors_.fetch_add(1);
    PORT_LOG_ERROR("[vulkan] %s: %s", id, data->pMessage);
  } else {
    self->validationWarnings_.fetch_add(1);
    PORT_LOG_WARN("[vulkan] %s: %s", id, data->pMessage);
  }
  return VK_FALSE;
}

}  // namespace port::vk
