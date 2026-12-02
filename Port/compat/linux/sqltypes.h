// Linux stand-in for <sqltypes.h>: the ODBC timestamp record used by
// Utility/Timestamp.h. Layout matches the Windows SDK (16 bytes).
#pragma once

#include <cstdint>

typedef std::int16_t SQLSMALLINT;
typedef std::uint16_t SQLUSMALLINT;
typedef std::uint32_t SQLUINTEGER;

struct TIMESTAMP_STRUCT {
  SQLSMALLINT year;
  SQLUSMALLINT month;
  SQLUSMALLINT day;
  SQLUSMALLINT hour;
  SQLUSMALLINT minute;
  SQLUSMALLINT second;
  SQLUINTEGER fraction;
};
static_assert(sizeof(TIMESTAMP_STRUCT) == 16);
