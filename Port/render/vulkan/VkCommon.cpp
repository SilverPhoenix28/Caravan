#include "render/vulkan/VkCommon.h"

#include <string>

namespace port::vk {

const char* ResultName(VkResult result) {
  switch (result) {
#define PORT_VK_RESULT_CASE(name) \
  case name:                      \
    return #name;
    PORT_VK_RESULT_CASE(VK_SUCCESS)
    PORT_VK_RESULT_CASE(VK_NOT_READY)
    PORT_VK_RESULT_CASE(VK_TIMEOUT)
    PORT_VK_RESULT_CASE(VK_EVENT_SET)
    PORT_VK_RESULT_CASE(VK_EVENT_RESET)
    PORT_VK_RESULT_CASE(VK_INCOMPLETE)
    PORT_VK_RESULT_CASE(VK_SUBOPTIMAL_KHR)
    PORT_VK_RESULT_CASE(VK_ERROR_OUT_OF_HOST_MEMORY)
    PORT_VK_RESULT_CASE(VK_ERROR_OUT_OF_DEVICE_MEMORY)
    PORT_VK_RESULT_CASE(VK_ERROR_INITIALIZATION_FAILED)
    PORT_VK_RESULT_CASE(VK_ERROR_DEVICE_LOST)
    PORT_VK_RESULT_CASE(VK_ERROR_MEMORY_MAP_FAILED)
    PORT_VK_RESULT_CASE(VK_ERROR_LAYER_NOT_PRESENT)
    PORT_VK_RESULT_CASE(VK_ERROR_EXTENSION_NOT_PRESENT)
    PORT_VK_RESULT_CASE(VK_ERROR_FEATURE_NOT_PRESENT)
    PORT_VK_RESULT_CASE(VK_ERROR_INCOMPATIBLE_DRIVER)
    PORT_VK_RESULT_CASE(VK_ERROR_TOO_MANY_OBJECTS)
    PORT_VK_RESULT_CASE(VK_ERROR_FORMAT_NOT_SUPPORTED)
    PORT_VK_RESULT_CASE(VK_ERROR_SURFACE_LOST_KHR)
    PORT_VK_RESULT_CASE(VK_ERROR_NATIVE_WINDOW_IN_USE_KHR)
    PORT_VK_RESULT_CASE(VK_ERROR_OUT_OF_DATE_KHR)
    PORT_VK_RESULT_CASE(VK_ERROR_INCOMPATIBLE_DISPLAY_KHR)
    PORT_VK_RESULT_CASE(VK_ERROR_VALIDATION_FAILED_EXT)
#undef PORT_VK_RESULT_CASE
  default:
    return "VK_ERROR_<unknown>";
  }
}

VulkanError::VulkanError(VkResult result, const char* expression, const char* file, int line)
    : std::runtime_error(std::string(expression) + " failed with " + ResultName(result) + " (" + file + ":" +
                         std::to_string(line) + ")"),
      result_(result) {}

VulkanError::VulkanError(VkResult result, const char* message)
    : std::runtime_error(std::string(message) + " (" + ResultName(result) + ")"), result_(result) {}

}  // namespace port::vk
