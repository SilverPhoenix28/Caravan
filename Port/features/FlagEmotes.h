// CARAVAN_FLAG_EMOTES: which flag emoticon each flag hotkey (Ctrl+1..9 in the
// default key map, HK_FLAG_1..HK_FLAG_10) shows.
//
// UIWindowMgr::SendFlagEffect picks the flag per service type: Korea gets one
// for hotkeys 1-9, Russia and Europe another order, Brazil, India and a few
// others one or two, and every other service (America, Japan, ...) none, so
// the hotkeys do nothing there. The FlagEmotes plugin of rodecomp-plugins
// replaces that choice with its `Flags` setting, a list of emoticon names
// (ET_FLAG, ET_BR_FLAG, ...) for hotkeys 1, 2, ...; an empty or missing entry
// keeps the client's choice. Caravan follows it. The names are looked up in
// the emotion tables of the data (CCashEmotionMgr::FindEmotionId), so a name
// the data does not have shows nothing, as in the client.
//
// Free of client headers (Port/tests/FeaturesTest.cpp).
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace caravan {

// HK_FLAG_10 - HK_FLAG_1 + 1: the flag hotkeys the client dispatches.
inline constexpr std::size_t kFlagHotkeys = 10;

// True when `name` can be an emoticon constant: letters, digits and '_',
// not starting with a digit (ET_FLAG, ET_INDONESIA_FLAG, ...).
inline bool IsEmotionName(const std::string& name) {
  if (name.empty() || (name[0] >= '0' && name[0] <= '9')) {
    return false;
  }
  for (const char c : name) {
    const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
    if (!ok) {
      return false;
    }
  }
  return true;
}

// The `Flags` entries as one name per flag hotkey (index 0 is hotkey 1); an
// empty name keeps the client's flag. Entries past the last hotkey are
// dropped, and an entry that is not an emoticon name is dropped too and
// reported in `bad` (the client would only look it up and find nothing).
inline std::vector<std::string> FlagEmoteNames(const std::vector<std::string>& entries, std::vector<std::string>& bad) {
  std::vector<std::string> names(kFlagHotkeys);
  bad.clear();
  for (std::size_t i = 0; i < entries.size(); ++i) {
    const std::string& entry = entries[i];
    if (entry.empty()) {
      continue;
    }
    if (i >= kFlagHotkeys || !IsEmotionName(entry)) {
      bad.push_back(entry);
      continue;
    }
    names[i] = entry;
  }
  return names;
}

}  // namespace caravan
