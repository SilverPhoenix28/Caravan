// DATA.INI's [Data] section for CARAVAN_DATA_INI, free of client headers so it
// can be unit-tested (Port/tests/features_test.cpp).
//
// The format the community clients use:
//
//   [Data]
//   0=custom.grf
//   1=rdata.grf
//   2=data.grf
//
// Key 0 has the highest priority. Keys 0 to 9 are read; section and key names
// are case-insensitive, values are trimmed, ';' and '#' start a comment line.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace caravan {

struct DataIniEntry {
  int key;           // 0..9
  std::string file;  // as written (Windows separators allowed)
};

// The [Data] entries of `text` (a whole DATA.INI) from key 9 down to key 0:
// the order to add them in, since the archive added last is searched first.
std::vector<DataIniEntry> ParseDataIni(std::string_view text);

}  // namespace caravan
