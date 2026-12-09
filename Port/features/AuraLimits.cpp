// See AuraLimits.h.
#include "features/AuraLimits.h"

#include <cstddef>

namespace caravan {

namespace {

std::string_view Trim(std::string_view text) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
    text.remove_prefix(1);
  }
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) {
    text.remove_suffix(1);
  }
  return text;
}

// A non-negative decimal number, the whole of `text`. Job ids and levels stay
// far below the limit; longer numbers are refused rather than wrapped.
bool ParseNumber(std::string_view text, int& out) {
  if (text.empty() || text.size() > 6) {
    return false;
  }
  out = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') {
      return false;
    }
    out = out * 10 + (c - '0');
  }
  return true;
}

// "first" or "first - last", first <= last.
bool ParseRange(std::string_view text, int& first, int& last) {
  const std::size_t dash = text.find('-');
  if (dash == std::string_view::npos) {
    if (!ParseNumber(Trim(text), first)) {
      return false;
    }
    last = first;
    return true;
  }
  return ParseNumber(Trim(text.substr(0, dash)), first) && ParseNumber(Trim(text.substr(dash + 1)), last) &&
         first <= last;
}

LevelAura ParseAura(std::string_view text) {
  if (text == "99") return LevelAura::Level99;
  if (text == "150") return LevelAura::Level150;
  if (text == "160") return LevelAura::Level160;
  if (text == "185") return LevelAura::Level185;
  if (text == "4th") return LevelAura::Level4th;
  return LevelAura::None;
}

}  // namespace

bool ParseAuraLimit(std::string_view text, AuraLimit& limit) {
  const std::size_t colon = text.find(':');
  const std::size_t equals = text.find('=');
  if (colon == std::string_view::npos || equals == std::string_view::npos || equals < colon) {
    return false;
  }
  limit.aura = ParseAura(Trim(text.substr(equals + 1)));
  return ParseRange(text.substr(0, colon), limit.firstJob, limit.lastJob) &&
         ParseRange(text.substr(colon + 1, equals - colon - 1), limit.minLevel, limit.maxLevel) &&
         limit.aura != LevelAura::None;
}

bool ParseAuraLimits(const std::vector<std::string>& entries, std::vector<AuraLimit>& limits, std::string& bad) {
  limits.clear();
  for (const std::string& entry : entries) {
    AuraLimit limit;
    if (!ParseAuraLimit(entry, limit)) {
      limits.clear();
      bad = entry;
      return false;
    }
    limits.push_back(limit);
  }
  return true;
}

LevelAura MatchAuraLimit(const std::vector<AuraLimit>& limits, int job, int level) {
  for (const AuraLimit& limit : limits) {
    if (job >= limit.firstJob && job <= limit.lastJob && level >= limit.minLevel && level <= limit.maxLevel) {
      return limit.aura;
    }
  }
  return LevelAura::None;
}

}  // namespace caravan
