#ifndef RAGNAROK_SOURCE_UTILITY_TEXT_GROUPEDINTEGER_H
#define RAGNAROK_SOURCE_UTILITY_TEXT_GROUPEDINTEGER_H

#include <string>

char* FormatGroupedInteger(int value, char* output, int capacity);
char* FormatGroupedInteger(std::int64_t value, char* output, int capacity);
#if defined(RODECOMP_PORT) && !defined(_WIN32) && !defined(__APPLE__)
inline char* FormatGroupedInteger(long long value, char* output, int capacity) {
  return FormatGroupedInteger(static_cast<std::int64_t>(value), output, capacity);
}
#endif

int ParseGroupedInteger(const char* text);
std::string FormatByteSize(std::uint64_t bytes, unsigned int precision);

const char* ReverseFindChar(const char* text, char target);

#endif
