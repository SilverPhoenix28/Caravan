// See CustomPaths.h.
#include "features/CustomPaths.h"

#include <cstddef>

#include "features/PluginSettings.h"

namespace caravan {

namespace {

struct Setting {
  std::string_view name;
  std::string_view originals[2];
};

// The files behind each setting of the CustomPaths plugin, as the client
// names them (Source/: CItemInfoMgr::Load, MapInfoMgr, CRuneSystemMgr, ...).
constexpr Setting kSettings[] = {
    {"DefaultBgm", {"bgm\\01.mp3"}},
    {"ItemInfo", {"System\\iteminfo_true.lub", "SystemEN\\iteminfo.lua"}},
    {"AchievementList", {"system\\Achievement_list.lub"}},
    {"MonsterSizeEffect", {"System\\monster_size_effect_new.lub"}},
    {"TownInfo", {"System\\Towninfo.lub"}},
    {"PetEvolution", {"system\\PetEvolutionCln_true.lub"}},
    {"Tipbox", {"System\\tipbox.lua", "System\\tipbox.lub"}},
    {"CheckAttendance", {"System\\CheckAttendance.lub"}},
    {"PrivateAirplane", {"System\\PrivateAirplane_True.lub"}},
    {"MapInfo", {"system\\mapInfo_true.lub"}},
    {"OngoingQuestInfoList", {"system\\OngoingQuestInfoList_True", "system\\OngoingQuestInfoList_Sakray"}},
    {"RecommendedQuestInfoList", {"system\\RecommendedQuestInfoList_True", "system\\RecommendedQuestInfoList_Sakray"}},
    {"Spopup", {"System\\spopup.lub"}},
    {"ChangeMaterial", {"System\\ChangeMaterial.lub"}},
    {"QuestClassificationInfo", {"System\\QuestClassificationInfo.lub"}},
    {"RuneDesc", {"System\\Rune\\rune_desc.lub"}},
    {"RuneSetDesc", {"System\\Rune\\runeset_desc.lub"}},
    {"ItemDecom", {"System\\Rune\\itemDecom.lub"}},
    {"RuneInfo", {"System\\Rune\\rune_info.lub"}},
    {"RuneSetInfo", {"System\\Rune\\runeset_info.lub"}},
    {"RuneSystemTable", {"System\\Rune\\runeSystem_table.lub"}},
    {"RuneSystemId", {"System\\Rune\\runesystemid.lub"}},
    {"RuneSystemInfo", {"System\\Rune\\runesystemInfo"}},
    {"RuneSetReward", {"System\\Rune\\runeset_reward.lub"}},
    {"ClientInfo", {"clientinfo.xml"}},
};

char Fold(char c) {
  if (c == '/') {
    return '\\';
  }
  return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

bool SameText(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (Fold(a[i]) != Fold(b[i])) {
      return false;
    }
  }
  return true;
}

bool HasExtension(std::string_view name) {
  const std::size_t dot = name.rfind('.');
  const std::size_t slash = name.find_last_of("\\/");
  return dot != std::string_view::npos && (slash == std::string_view::npos || dot > slash);
}

}  // namespace

std::vector<CustomPathSetting> ParseCustomPathsToml(std::string_view text) {
  std::vector<CustomPathSetting> result;
  for (PluginSetting& setting : ParsePluginSettings(text)) {
    if (setting.isString && !setting.value.empty()) {
      result.push_back({std::move(setting.name), std::move(setting.value)});
    }
  }
  return result;
}

std::vector<std::string_view> CustomPathOriginals(std::string_view setting) {
  std::vector<std::string_view> result;
  for (const Setting& entry : kSettings) {
    if (SameText(entry.name, setting)) {
      for (const std::string_view original : entry.originals) {
        if (!original.empty()) {
          result.push_back(original);
        }
      }
    }
  }
  return result;
}

void PathRedirects::Add(std::string original, std::string replacement) {
  m_entries.emplace_back(std::move(original), std::move(replacement));
}

bool PathRedirects::Resolve(std::string_view path, std::string& out) const {
  for (const auto& [original, replacement] : m_entries) {
    std::string_view extension;
    std::size_t length = original.size();
    if (!HasExtension(original)) {
      const std::size_t dot = path.rfind('.');
      if (dot == std::string_view::npos) {
        continue;
      }
      extension = path.substr(dot);
      if (!SameText(extension, ".lub") && !SameText(extension, ".lua")) {
        continue;
      }
      length += extension.size();
    }
    if (path.size() < length) {
      continue;
    }
    const std::size_t start = path.size() - length;
    if (start > 0 && path[start - 1] != '\\' && path[start - 1] != '/') {
      continue;
    }
    if (!SameText(path.substr(start, original.size()), original)) {
      continue;
    }
    out.assign(path.substr(0, start));
    out += replacement;
    out += extension;
    return true;
  }
  return false;
}

}  // namespace caravan
