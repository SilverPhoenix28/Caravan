// See BuiltInSettings.h.
#include "features/BuiltInSettings.h"

#include <string_view>

#include "platform/Log.h"

namespace caravan {

std::vector<PluginSetting> LoadBuiltInSettings(const char* plugin, const char* text, std::size_t size,
                                               const char* source) {
  std::vector<PluginSetting> settings = ParsePluginSettings(std::string_view(text, size));
  PORT_LOG_INFO("%s: settings from the built-in %s (%u values)", plugin, source,
                static_cast<unsigned>(settings.size()));
  return settings;
}

}  // namespace caravan
