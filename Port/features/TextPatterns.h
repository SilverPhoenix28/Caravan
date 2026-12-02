// Pattern rewriting for CARAVAN_TRANSLATE_TEXT, free of client headers so it
// can be unit-tested (Port/tests/FeaturesTest.cpp).
//
// A pattern is literal text where "%d" matches a run of one or more digits;
// the replacement's "%d"s take those numbers in order. Text is CP949: a lead
// byte (>= 0x81) and its trail byte are copied together, so a match never
// starts on a trail byte, and a pattern that starts with "%d" only matches at
// the start of a number.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace caravan {

struct TextPattern {
  std::string find;     // CP949
  std::string replace;  // ASCII
};

// Rewrites every pattern occurrence in `text` into `out`; false (and `out`
// untouched) when nothing matched. Text without a byte >= 0x80 cannot hold
// Korean and returns false after one scan.
bool RewriteText(std::string_view text, const std::vector<TextPattern>& patterns, std::string& out);

}  // namespace caravan
