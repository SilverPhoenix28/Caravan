// CARAVAN_AURA_LIMITS: which max-level aura a character shows, from a list of
// job and base level ranges instead of the game's rules.
//
// The client decides in CGameActor::UpdateMaxLevelAura: each job group has its
// own maximum base level (CSession::m_maxBaseLevel, m_maxBaseLevelUpperJob,
// m_maxBaseLevel4th, ...) and only a character at exactly that level gets the
// group's aura (99, 150, 160, 185 or the fourth-job one). Servers with other
// level caps, or auras over a range of levels, cannot express that. The Auras
// plugin of rodecomp-plugins replaces the rule with its `AuraLimits` setting;
// Caravan follows the same format and decisions:
//
//   "firstJob[-lastJob] : minLevel[-maxLevel] = aura"   aura: 99 150 160 185 4th
//
// The first entry whose job range holds the actor's effective job and whose
// level range holds its base level gives the aura; no match gives none. The
// client's "hide aura" option still wins. This header is free of client
// headers (Port/tests/FeaturesTest.cpp).
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace caravan {

// The client's auras, named as in the setting. Features.cpp maps each to the
// actor message that makes it (AM_MAKE_LEVEL99_EFFECT, ...).
enum class LevelAura { None, Level99, Level150, Level160, Level185, Level4th };

struct AuraLimit {
  int firstJob = 0;
  int lastJob = 0;
  int minLevel = 0;
  int maxLevel = 0;
  LevelAura aura = LevelAura::None;
};

// One entry of the setting. False (and `limit` unspecified) when it is not
// 'firstJob[-lastJob] : minLevel[-maxLevel] = 99|150|160|185|4th' with
// non-negative ranges whose first number is not above the last.
bool ParseAuraLimit(std::string_view text, AuraLimit& limit);

// Every entry of `entries`. On the first malformed one, returns false with its
// text in `bad` and `limits` empty: like the plugin, a list with a mistake is
// not applied in part.
bool ParseAuraLimits(const std::vector<std::string>& entries, std::vector<AuraLimit>& limits, std::string& bad);

// The aura of an actor with effective job `job` at base level `level`: the
// first matching entry's, LevelAura::None when none matches.
LevelAura MatchAuraLimit(const std::vector<AuraLimit>& limits, int job, int level);

}  // namespace caravan
