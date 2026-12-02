// Path redirects for CARAVAN_CUSTOM_PATHS, free of client headers so they can
// be unit-tested (Port/tests/FeaturesTest.cpp).
//
// The settings are in the CustomPaths plugin's format (its CustomPaths.toml),
// built into the client at compile time (CARAVAN_CUSTOM_PATHS_FILE, or
// Port/features/defaults/CustomPaths.toml), so the client does not depend on
// the RO folder's plugins/: each [settings.<Name>] with a non-empty `value`
// replaces the files the client loads for that setting (see CustomPathOriginals()).
#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace caravan {

struct CustomPathSetting {
  std::string name;   // "ItemInfo"
  std::string value;  // "SystemEN\\itemInfo.lua"
};

// The [settings.<Name>] sections of a CustomPaths.toml with a non-empty
// `value = '...'` (or "..."), in file order.
std::vector<CustomPathSetting> ParseCustomPathsToml(std::string_view text);

// The client's own names of the files a setting replaces (as the client passes
// them; a name without extension stands for its .lub and its .lua), empty for
// a setting with no file (unknown, or "Licence", handled on its own).
std::vector<std::string_view> CustomPathOriginals(std::string_view setting);

class PathRedirects {
 public:
  void Add(std::string original, std::string replacement);
  bool Empty() const { return m_entries.empty(); }

  // When `path` ends with an original name (whole components, ASCII case and
  // '/' or '\\' ignored), writes `path` with that name replaced to `out` and
  // returns true. The text before the name is kept, so "data\\clientinfo.xml"
  // follows a "clientinfo.xml" redirect; an original without extension keeps
  // the extension of `path` (".lub" or ".lua").
  bool Resolve(std::string_view path, std::string& out) const;

 private:
  std::vector<std::pair<std::string, std::string>> m_entries;
};

}  // namespace caravan
