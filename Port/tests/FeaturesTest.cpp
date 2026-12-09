// Caravan's optional capabilities, the parts that need no client:
// DATA.INI parsing (CARAVAN_DATA_INI), text patterns (CARAVAN_TRANSLATE_TEXT),
// path redirects (CARAVAN_CUSTOM_PATHS), the inventory tab strip layout
// (CARAVAN_INVENTORY_ICON_TABS), the aura limits (CARAVAN_AURA_LIMITS) and
// the flag emote names (CARAVAN_FLAG_EMOTES).
#include <string>
#include <vector>

#include "TestMain.h"
#include "features/AuraLimits.h"
#include "features/CustomPaths.h"
#include "features/DataIni.h"
#include "features/FlagEmotes.h"
#include "features/InventoryTabs.h"
#include "features/PluginSettings.h"
#include "features/TextPatterns.h"

namespace {

void TestDataIni() {
  const std::string ini =
      "; comment\r\n"
      "[Patch]\r\n"
      "0=ignored.grf\r\n"
      "[data]\r\n"
      "2 = data.grf \r\n"
      "0=custom\\my.grf\r\n"
      "1=rdata.grf\r\n"
      "10=too-high.grf\r\n"
      "x=bad.grf\r\n"
      "3=\r\n"
      "[Other]\r\n"
      "4=other.grf\r\n";
  const std::vector<caravan::DataIniEntry> entries = caravan::ParseDataIni(ini);
  // Added from key 9 down to key 0: key 0 is added last and searched first.
  PORT_CHECK(entries.size() == 3);
  if (entries.size() == 3) {
    PORT_CHECK(entries[0].key == 2 && entries[0].file == "data.grf");
    PORT_CHECK(entries[1].key == 1 && entries[1].file == "rdata.grf");
    PORT_CHECK(entries[2].key == 0 && entries[2].file == "custom\\my.grf");
  }
  PORT_CHECK(caravan::ParseDataIni("").empty());
  PORT_CHECK(caravan::ParseDataIni("[Data]\n").empty());
  // A key repeated: the last one counts.
  const auto repeated = caravan::ParseDataIni("[Data]\n0=a.grf\n0=b.grf\n");
  PORT_CHECK(repeated.size() == 1 && repeated[0].file == "b.grf");
}

void TestTextPatterns() {
  // CP949: "%d개" (count), "닫기" (close), "%d년 %d월" (year, month).
  const std::vector<caravan::TextPattern> patterns = {
      {"%d\xB0\xB3", "%d ea"},
      {"\xB4\xDD\xB1\xE2", "Close"},
      {"%d\xB3\xE2 %d\xBF\xF9", "%d/%d"},
  };
  std::string out;

  // ASCII text is never rewritten.
  PORT_CHECK(!caravan::RewriteText("Close 12", patterns, out));

  PORT_CHECK(caravan::RewriteText("\xB4\xDD\xB1\xE2", patterns, out) && out == "Close");
  PORT_CHECK(caravan::RewriteText("x 25\xB0\xB3 y", patterns, out) && out == "x 25 ea y");
  PORT_CHECK(caravan::RewriteText("2026\xB3\xE2 12\xBF\xF9", patterns, out) && out == "2026/12");
  // Two matches in one text.
  PORT_CHECK(caravan::RewriteText("3\xB0\xB3\xB4\xDD\xB1\xE2", patterns, out) && out == "3 eaClose");

  // Korean text that matches nothing stays untouched (and `out` too).
  out = "unchanged";
  PORT_CHECK(!caravan::RewriteText("\xC7\xD1\xB1\xDB", patterns, out) && out == "unchanged");

  // A match never starts on a trail byte: "\xB0\xB4" + "\xDD\xB1" + "\xE2.." are
  // other characters whose bytes happen to contain the pattern's.
  PORT_CHECK(!caravan::RewriteText("\xB0\xB4\xDD\xB1\xE2\xB0", patterns, out));

  // "%d" needs at least one digit.
  PORT_CHECK(!caravan::RewriteText("\xB0\xB3", patterns, out));
}

void TestCustomPathsToml() {
  const std::string toml =
      "name = \"CustomPaths\"\r\n"
      "[dependencies]\r\n"
      "value = 'not a setting'\r\n"
      "[settings.ItemInfo]\r\n"
      "type = \"string\"\r\n"
      "default = \"\"\r\n"
      "value = 'SystemEN\\itemInfo.lua'\r\n"
      "\r\n"
      "[settings.ClientInfo]\r\n"
      "default = \"\"\r\n"
      "# no value: the client's file\r\n"
      "[settings.MapInfo]\r\n"
      "value = \"SystemEN\\\\mapInfo.lub\"   # basic string\r\n"
      "[settings.Empty]\r\n"
      "value = ''\r\n";
  const std::vector<caravan::CustomPathSetting> settings = caravan::ParseCustomPathsToml(toml);
  PORT_CHECK(settings.size() == 2);
  if (settings.size() == 2) {
    PORT_CHECK(settings[0].name == "ItemInfo" && settings[0].value == "SystemEN\\itemInfo.lua");
    PORT_CHECK(settings[1].name == "MapInfo" && settings[1].value == "SystemEN\\mapInfo.lub");
  }
  PORT_CHECK(caravan::CustomPathOriginals("iteminfo").size() == 2);
  PORT_CHECK(caravan::CustomPathOriginals("Licence").empty());
  PORT_CHECK(caravan::CustomPathOriginals("Nonsense").empty());
}

void TestPluginSettings() {
  const std::string toml =
      "name = \"ServiceFixes\"\r\n"
      "[settings.KoreanExternalSettings]\r\n"
      "type = \"bool\"\r\n"
      "default = true\r\n"
      "value = true\r\n"
      "[settings.NoMessageRot]\r\n"
      "default = true\r\n"
      "value = false   # changed\r\n"
      "[settings.ServiceFlags]\r\n"
      "default = false\r\n"
      "[settings.Label]\r\n"
      "value = 'true'\r\n";
  const std::vector<caravan::PluginSetting> settings = caravan::ParsePluginSettings(toml);
  PORT_CHECK(settings.size() == 4);
  PORT_CHECK(caravan::PluginSettingBool(settings, "KoreanExternalSettings", false));
  // `value` wins over `default`, a comment after it is ignored.
  PORT_CHECK(!caravan::PluginSettingBool(settings, "NoMessageRot", true));
  // No `value`: the `default`.
  PORT_CHECK(!caravan::PluginSettingBool(settings, "ServiceFlags", true));
  // A string is not a boolean; an absent setting takes the fallback.
  PORT_CHECK(caravan::PluginSettingBool(settings, "Label", false) == false);
  PORT_CHECK(caravan::PluginSettingBool(settings, "Missing", true));
  // `default` after `value` does not undo it.
  const auto reordered = caravan::ParsePluginSettings("[settings.A]\nvalue = false\ndefault = true\n");
  PORT_CHECK(!caravan::PluginSettingBool(reordered, "A", true));
}

// `list` settings: one line as the plugin manager writes them, or spread over
// lines with comments and a trailing comma as people write them.
void TestPluginSettingLists() {
  const std::string toml =
      "[settings.AuraSprites]\n"
      "default = false\n"
      "[settings.AuraLimits]\n"
      "type = \"list\"\n"
      "of = \"string\"\n"
      "default = []\n"
      "value = [\n"
      "  \"4053-4113 : 150-159 = 150\",  # third jobs\n"
      "  # a comment line, with a ] in it\n"
      "  '0 : 99 = 99',\n"
      "]\n"
      "[settings.After]\n"
      "value = true\n";
  const std::vector<caravan::PluginSetting> settings = caravan::ParsePluginSettings(toml);
  PORT_CHECK((caravan::PluginSettingList(settings, "AuraLimits") ==
              std::vector<std::string>{"4053-4113 : 150-159 = 150", "0 : 99 = 99"}));
  // The lines after the array are still read.
  PORT_CHECK(caravan::PluginSettingBool(settings, "After", false));
  PORT_CHECK(caravan::PluginSettingList(settings, "AuraSprites").empty());
  PORT_CHECK(caravan::PluginSettingList(settings, "Missing").empty());

  const auto oneLine = caravan::ParsePluginSettings("[settings.L]\nvalue = [\"a, b\", 'c']  # x\n");
  PORT_CHECK((caravan::PluginSettingList(oneLine, "L") == std::vector<std::string>{"a, b", "c"}));
  // An empty `value` wins over a non-empty `default`.
  const auto emptied = caravan::ParsePluginSettings("[settings.L]\ndefault = [\"a\"]\nvalue = []\n");
  PORT_CHECK(emptied.size() == 1 && emptied[0].isList && emptied[0].items.empty());
  // Not an array of strings: ignored.
  PORT_CHECK(caravan::PluginSettingList(caravan::ParsePluginSettings("[settings.L]\nvalue = [1, 2]\n"), "L").empty());
  PORT_CHECK(caravan::PluginSettingList(caravan::ParsePluginSettings("[settings.L]\nvalue = [\"a\"\n"), "L").empty());
}

void TestPluginSettingValues() {
  const auto settings = caravan::ParsePluginSettings(
      "[settings.Limit]\ndefault = 2\nvalue = 7\n"
      "[settings.Big]\nvalue = 900\n"
      "[settings.Pitch]\nvalue = -45.5\n"
      "[settings.Whole]\nvalue = -40\n"
      "[settings.Mode]\nvalue = \"Custom\"\n"
      "[settings.Bad]\nvalue = 12abc\n");
  PORT_CHECK(caravan::PluginSettingInt(settings, "Limit", 2, 0, 127) == 7);
  PORT_CHECK(caravan::PluginSettingInt(settings, "Big", 2, 0, 127) == 127);  // clamped
  PORT_CHECK(caravan::PluginSettingInt(settings, "Bad", 2, 0, 127) == 2);
  PORT_CHECK(caravan::PluginSettingInt(settings, "Mode", 2, 0, 127) == 2);  // a string
  PORT_CHECK(caravan::PluginSettingInt(settings, "Missing", 5, 0, 127) == 5);
  PORT_CHECK(caravan::PluginSettingFloat(settings, "Pitch", -45, -65, -35) == -45.5);
  PORT_CHECK(caravan::PluginSettingFloat(settings, "Whole", -45, -65, -35) == -40.0);
  PORT_CHECK(caravan::PluginSettingFloat(settings, "Limit", 0, -65, -35) == -35.0);  // clamped
  PORT_CHECK(caravan::PluginSettingFloat(settings, "Bad", 1.5, 0, 10) == 1.5);
  PORT_CHECK(caravan::PluginSettingString(settings, "Mode", "Default") == "Custom");
  PORT_CHECK(caravan::PluginSettingString(settings, "Limit", "Default") == "Default");  // not a string
  PORT_CHECK(caravan::PluginSettingString(settings, "Missing", "Default") == "Default");
}

void TestAuraLimits() {
  caravan::AuraLimit limit;
  PORT_CHECK(caravan::ParseAuraLimit("4053-4113 : 150-159 = 150", limit));
  PORT_CHECK(limit.firstJob == 4053 && limit.lastJob == 4113 && limit.minLevel == 150 && limit.maxLevel == 159 &&
             limit.aura == caravan::LevelAura::Level150);
  // Single numbers, no spaces.
  PORT_CHECK(caravan::ParseAuraLimit("0:99=99", limit));
  PORT_CHECK(limit.firstJob == 0 && limit.lastJob == 0 && limit.minLevel == 99 && limit.maxLevel == 99 &&
             limit.aura == caravan::LevelAura::Level99);
  PORT_CHECK(caravan::ParseAuraLimit(" 4252 - 4319 : 200 - 275 = 4th ", limit) &&
             limit.aura == caravan::LevelAura::Level4th);
  PORT_CHECK(caravan::ParseAuraLimit("1:1=160", limit) && limit.aura == caravan::LevelAura::Level160);
  PORT_CHECK(caravan::ParseAuraLimit("1:1=185", limit) && limit.aura == caravan::LevelAura::Level185);

  // Malformed: unknown aura, reversed range, negative or missing numbers,
  // parts out of order, text after the aura.
  PORT_CHECK(!caravan::ParseAuraLimit("1 : 99 = 100", limit));
  PORT_CHECK(!caravan::ParseAuraLimit("10-5 : 99 = 99", limit));
  PORT_CHECK(!caravan::ParseAuraLimit("-5 : 99 = 99", limit));
  PORT_CHECK(!caravan::ParseAuraLimit("1 : 99- = 99", limit));
  PORT_CHECK(!caravan::ParseAuraLimit("1 = 99 : 99", limit));
  PORT_CHECK(!caravan::ParseAuraLimit("1 : 99 = 99 x", limit));
  PORT_CHECK(!caravan::ParseAuraLimit("1 2 : 99 = 99", limit));
  PORT_CHECK(!caravan::ParseAuraLimit("", limit));

  std::vector<caravan::AuraLimit> limits;
  std::string bad;
  PORT_CHECK(caravan::ParseAuraLimits({"4053-4113 : 150-159 = 150", "0-5000 : 99-999 = 99"}, limits, bad));
  PORT_CHECK(limits.size() == 2);
  // The first matching entry wins; outside every range, no aura.
  PORT_CHECK(caravan::MatchAuraLimit(limits, 4060, 155) == caravan::LevelAura::Level150);
  PORT_CHECK(caravan::MatchAuraLimit(limits, 4060, 160) == caravan::LevelAura::Level99);
  PORT_CHECK(caravan::MatchAuraLimit(limits, 7, 99) == caravan::LevelAura::Level99);
  PORT_CHECK(caravan::MatchAuraLimit(limits, 7, 98) == caravan::LevelAura::None);
  PORT_CHECK(caravan::MatchAuraLimit(limits, 6000, 99) == caravan::LevelAura::None);
  PORT_CHECK(caravan::MatchAuraLimit({}, 7, 99) == caravan::LevelAura::None);

  // One bad entry: nothing is applied, and the entry is named.
  PORT_CHECK(!caravan::ParseAuraLimits({"0 : 99 = 99", "oops"}, limits, bad));
  PORT_CHECK(limits.empty() && bad == "oops");
}

void TestFlagEmoteNames() {
  std::vector<std::string> bad;
  // Index 0 is hotkey 1; an empty entry keeps the client's flag.
  std::vector<std::string> names = caravan::FlagEmoteNames({"ET_FLAG", "", "ET_BR_FLAG"}, bad);
  PORT_CHECK(names.size() == caravan::kFlagHotkeys && bad.empty());
  PORT_CHECK(names[0] == "ET_FLAG" && names[1].empty() && names[2] == "ET_BR_FLAG" && names[3].empty());

  // Not a name, or past the tenth hotkey: dropped and reported.
  const std::vector<std::string> eleven = {"A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K"};
  names = caravan::FlagEmoteNames(eleven, bad);
  PORT_CHECK(names[9] == "J" && (bad == std::vector<std::string>{"K"}));
  names = caravan::FlagEmoteNames({"ET FLAG", "9FLAG", "ET_FLAG9"}, bad);
  PORT_CHECK(names[0].empty() && names[1].empty() && names[2] == "ET_FLAG9");
  PORT_CHECK((bad == std::vector<std::string>{"ET FLAG", "9FLAG"}));

  // No entries: every hotkey keeps the client's flag.
  PORT_CHECK(caravan::FlagEmoteNames({}, bad) == std::vector<std::string>(caravan::kFlagHotkeys));
}

void TestPathRedirects() {
  caravan::PathRedirects redirects;
  redirects.Add("System\\iteminfo_true.lub", "SystemEN\\itemInfo.lua");
  redirects.Add("system\\OngoingQuestInfoList_True", "SystemEN\\OngoingQuests");
  redirects.Add("clientinfo.xml", "sclientinfo.xml");
  std::string out;

  // Case and separators ignored; the client's literal is replaced whole.
  PORT_CHECK(redirects.Resolve("SYSTEM/itemInfo_true.lub", out) && out == "SystemEN\\itemInfo.lua");
  // The text before the name is kept (CFile adds "data\\", LuaScript "LuaFiles514\\").
  PORT_CHECK(redirects.Resolve("data\\clientinfo.xml", out) && out == "data\\sclientinfo.xml");
  // No extension in the setting: .lub and .lua both follow, keeping theirs.
  PORT_CHECK(redirects.Resolve("system\\OngoingQuestInfoList_True.lub", out) && out == "SystemEN\\OngoingQuests.lub");
  PORT_CHECK(redirects.Resolve("LuaFiles514\\system\\OngoingQuestInfoList_True.lua", out) &&
             out == "LuaFiles514\\SystemEN\\OngoingQuests.lua");
  PORT_CHECK(!redirects.Resolve("system\\OngoingQuestInfoList_True.txt", out));
  // Whole components only.
  PORT_CHECK(!redirects.Resolve("data\\myclientinfo.xml", out));
  PORT_CHECK(!redirects.Resolve("System\\iteminfo_true.lub.bak", out));
  PORT_CHECK(!redirects.Resolve("SystemEN\\itemInfo.lua", out));
  PORT_CHECK(!redirects.Resolve("", out));
}

// The tab_pri strips are 21x134 with four tabs, their borders 33 rows apart
// (rows 1, 34, 67, 100, 133). UITabControl steps by height - 1 and is
// sum(height - 1) + 1 tall: the heights must make it exactly 134 tall with
// 33-row steps, or the bitmap would be cut or the tabs misplaced.
void TestTabStripHeights() {
  const std::vector<int> heights = caravan::TabStripHeights(134, 4);
  PORT_CHECK((heights == std::vector<int>{34, 34, 34, 35}));
  int offset = 0;
  std::vector<int> borders;
  for (const int height : heights) {
    borders.push_back(offset);
    offset += height - 1;
  }
  PORT_CHECK((borders == std::vector<int>{0, 33, 66, 99}));
  PORT_CHECK(offset + 1 == 134);
  PORT_CHECK((caravan::TabStripHeights(10, 1) == std::vector<int>{10}));
  PORT_CHECK(caravan::TabStripHeights(134, 0).empty());
  PORT_CHECK(caravan::TabStripHeights(5, 4).empty());
}

}  // namespace

int main() {
  TestDataIni();
  TestTextPatterns();
  TestCustomPathsToml();
  TestPluginSettings();
  TestPluginSettingLists();
  TestPluginSettingValues();
  TestAuraLimits();
  TestFlagEmoteNames();
  TestPathRedirects();
  TestTabStripHeights();
  return port::test::Finish();
}
