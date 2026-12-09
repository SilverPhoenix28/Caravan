// The settings files of the rodecomp-plugins (plugins/<Name>.toml), in the
// form Caravan builds into the client (Port/cmake/CaravanFeatures.cmake), so a
// plugin's file can be reused as it is. Free of client headers
// (Port/tests/FeaturesTest.cpp).
//
// Only the part the plugins write is understood: [settings.<Name>] sections
// holding `default = ...` and, once the user changed it, `value = ...`, each a
// string ('...' or "..."), a bare word (true, false, a number) or an array of
// strings (["a", 'b'], which may span lines, as `list` settings are written).
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace caravan {

struct PluginSetting {
  std::string name;   // "KoreanExternalSettings"
  std::string value;  // `value`, else `default`; strings without their quotes
  bool isString = false;
  bool isList = false;              // an array: its strings are in `items`
  std::vector<std::string> items;
};

// Every [settings.<Name>] with a `value` or a `default`, in file order.
std::vector<PluginSetting> ParsePluginSettings(std::string_view text);

// The boolean setting `name`: true / false as written, `fallback` when absent
// or not a boolean.
bool PluginSettingBool(const std::vector<PluginSetting>& settings, std::string_view name, bool fallback);

// The list setting `name`: its strings, empty when absent or not a list.
std::vector<std::string> PluginSettingList(const std::vector<PluginSetting>& settings, std::string_view name);

// The integer setting `name`, clamped to [min, max]; `fallback` when absent
// or not a whole number (the plugins' `int` settings).
long PluginSettingInt(const std::vector<PluginSetting>& settings, std::string_view name, long fallback, long min,
                      long max);

// The number setting `name` (an integer or a decimal), clamped to [min, max];
// `fallback` when absent or not a number (the plugins' `float` settings).
double PluginSettingFloat(const std::vector<PluginSetting>& settings, std::string_view name, double fallback,
                          double min, double max);

// The string setting `name` (the plugins' `string` and `enum` settings);
// `fallback` when absent or not a string.
std::string PluginSettingString(const std::vector<PluginSetting>& settings, std::string_view name,
                                std::string_view fallback);

}  // namespace caravan
