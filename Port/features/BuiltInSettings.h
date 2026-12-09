// The settings of a plugin capability (Port/features/plugins/<Plugin>.cpp):
// its <Plugin>.toml, built into the client at compile time
// (caravan_plugin_capability in Port/cmake/CaravanFeatures.cmake), in the
// rodecomp-plugins' format, so a plugin's own file can be given as it is.
#pragma once

#include <cstddef>
#include <vector>

#include "features/PluginSettings.h"

namespace caravan {

// Parses the built-in text of `plugin`'s settings and logs where it came
// from. Callers keep the result in a function-local static: the file is
// parsed once, on the capability's first use.
std::vector<PluginSetting> LoadBuiltInSettings(const char* plugin, const char* text, std::size_t size,
                                               const char* source);

}  // namespace caravan

// The settings built in for `Plugin` (the generated Caravan<Plugin>.h must be
// included): a std::vector<caravan::PluginSetting>.
#define CARAVAN_BUILT_IN_SETTINGS(Plugin)                                                                \
  caravan::LoadBuiltInSettings(#Plugin, kCaravanEmbedded##Plugin, sizeof(kCaravanEmbedded##Plugin) - 1, \
                               kCaravanEmbedded##Plugin##Source)
