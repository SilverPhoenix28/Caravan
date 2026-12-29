// Linux: code page conversions (MultiByteToWideChar & co.), the DBCS helpers
// of user32 and the MSVC multibyte CRT, and the ANSI string functions.
//
// Double-byte code pages (949 Korean, 936, 950, 932) are converted through
// iconv one character at a time and cached in a 64K-entry table per code page,
// so repeated text conversions (the UI converts every string it draws) cost a
// table lookup. UTF-8 (65001) is decoded directly.
#include <iconv.h>

#include <array>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <strings.h>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "Win32Internal.h"
#include "mbstring.h"
#include "platform/Log.h"
#include "platform/NoDestroy.h"

namespace port::win32 {

namespace {

constexpr wchar_t kReplacement = 0xFFFD;

const char* IconvName(UINT codePage) {
  switch (codePage) {
    case 949: return "CP949";
    case 936: return "GBK";
    case 950: return "BIG5";
    case 932: return "CP932";
    case 874: return "CP874";
    case 1250: return "CP1250";
    case 1251: return "CP1251";
    case 1252: return "CP1252";
    case 1253: return "CP1253";
    case 1254: return "CP1254";
    case 1255: return "CP1255";
    case 1256: return "CP1256";
    case 1257: return "CP1257";
    case 1258: return "CP1258";
    default: return nullptr;
  }
}

bool IsDoubleByte(UINT codePage) {
  return codePage == 949 || codePage == 936 || codePage == 950 || codePage == 932;
}

// Converts one character (1 or 2 bytes) of `codePage` with iconv.
wchar_t ConvertOne(UINT codePage, const char* bytes, std::size_t size) {
  const char* name = IconvName(codePage);
  if (name == nullptr) {
    return static_cast<unsigned char>(bytes[0]) < 0x80 ? static_cast<wchar_t>(bytes[0]) : kReplacement;
  }
  // wchar_t is UTF-32 on Linux and macOS. Apple's libiconv converts to
  // "WCHAR_T" through the C locale and rejects every double-byte character
  // ("Illegal byte sequence"), so the Korean text became '?'; the explicit
  // encoding works with both glibc and libiconv.
#if defined(__APPLE__)
  static_assert(sizeof(wchar_t) == 4, "wchar_t is UTF-32 on macOS");
  iconv_t converter = iconv_open("UTF-32LE", name);
#else
  iconv_t converter = iconv_open("WCHAR_T", name);
#endif
  if (converter == reinterpret_cast<iconv_t>(-1)) {
    return kReplacement;
  }
  char input[2] = {bytes[0], size > 1 ? bytes[1] : '\0'};
  wchar_t output = 0;
  char* in = input;
  char* out = reinterpret_cast<char*>(&output);
  std::size_t inLeft = size;
  std::size_t outLeft = sizeof(output);
  const std::size_t status = iconv(converter, &in, &inLeft, &out, &outLeft);
  iconv_close(converter);
  return status == static_cast<std::size_t>(-1) || outLeft != 0 ? kReplacement : output;
}

// Forward and reverse tables of one code page. Entry `code` is the character
// (lead << 8 | trail) for double-byte characters, or the byte value for
// single-byte ones; 0 means "not converted yet".
struct CodePageTable {
  std::vector<wchar_t> forward = std::vector<wchar_t>(65536, 0);
  std::unordered_map<wchar_t, std::uint16_t> reverse;
  bool reverseBuilt = false;
};

PORT_NO_DESTROY std::mutex g_tableMutex;
// Function-local, because global constructors of the client already open
// files (and so convert paths) before this unit's globals would be built.
CodePageTable& TableFor(UINT codePage) {
  static std::unordered_map<UINT, std::unique_ptr<CodePageTable>> tables;
  auto& table = tables[codePage];
  if (!table) {
    table = std::make_unique<CodePageTable>();
  }
  return *table;
}

wchar_t Lookup(CodePageTable& table, UINT codePage, std::uint16_t code, bool doubleByte) {
  wchar_t& entry = table.forward[code];
  if (entry == 0 && code != 0) {
    char bytes[2] = {static_cast<char>(doubleByte ? code >> 8 : code), static_cast<char>(code & 0xFF)};
    entry = ConvertOne(codePage, bytes, doubleByte ? 2 : 1);
  }
  return entry;
}

void BuildReverse(CodePageTable& table, UINT codePage) {
  if (table.reverseBuilt) {
    return;
  }
  for (unsigned byte = 1; byte < 256; ++byte) {
    if (!IsLeadByte(codePage, static_cast<BYTE>(byte))) {
      const wchar_t wide = Lookup(table, codePage, static_cast<std::uint16_t>(byte), false);
      if (wide != kReplacement) {
        table.reverse.emplace(wide, static_cast<std::uint16_t>(byte));
      }
      continue;
    }
    for (unsigned trail = 0x40; trail < 256; ++trail) {
      const auto code = static_cast<std::uint16_t>(byte << 8 | trail);
      const wchar_t wide = Lookup(table, codePage, code, true);
      if (wide != kReplacement) {
        table.reverse.emplace(wide, code);
      }
    }
  }
  table.reverseBuilt = true;
}

void AppendUtf8(std::string& out, char32_t code) {
  if (code < 0x80) {
    out += static_cast<char>(code);
  } else if (code < 0x800) {
    out += static_cast<char>(0xC0 | (code >> 6));
    out += static_cast<char>(0x80 | (code & 0x3F));
  } else if (code < 0x10000) {
    out += static_cast<char>(0xE0 | (code >> 12));
    out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (code & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (code >> 18));
    out += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (code & 0x3F));
  }
}

}  // namespace

UINT AnsiCodePage() {
  static const UINT codePage = [] {
    const char* value = std::getenv("RODECOMP_CODEPAGE");
    const long parsed = value != nullptr ? std::strtol(value, nullptr, 10) : 0;
    return parsed > 0 ? static_cast<UINT>(parsed) : 949u;
  }();
  return codePage;
}

UINT ResolveCodePage(UINT codePage) {
  // CP_ACP (0), CP_OEMCP (1), CP_MACCP (2), CP_THREAD_ACP (3).
  return codePage <= 3 ? AnsiCodePage() : codePage;
}

bool IsLeadByte(UINT codePage, BYTE byte) {
  switch (ResolveCodePage(codePage)) {
    case 949:
    case 936:
    case 950:
      return byte >= 0x81 && byte <= 0xFE;
    case 932:
      return (byte >= 0x81 && byte <= 0x9F) || (byte >= 0xE0 && byte <= 0xFC);
    default:
      return false;
  }
}

std::wstring Utf8ToWide(std::string_view text) {
  std::wstring out;
  out.reserve(text.size());
  for (std::size_t index = 0; index < text.size();) {
    const auto byte = static_cast<unsigned char>(text[index]);
    int extra = byte < 0x80 ? 0 : (byte >> 5) == 6 ? 1 : (byte >> 4) == 14 ? 2 : (byte >> 3) == 30 ? 3 : -1;
    if (extra < 0 || index + extra >= text.size() + (extra == 0 ? 1 : 0)) {
      out += kReplacement;
      ++index;
      continue;
    }
    char32_t code = extra == 0 ? byte : byte & (0x3F >> extra);
    bool valid = true;
    for (int part = 1; part <= extra; ++part) {
      const auto next = static_cast<unsigned char>(text[index + part]);
      if ((next & 0xC0) != 0x80) {
        valid = false;
        break;
      }
      code = (code << 6) | (next & 0x3F);
    }
    if (!valid) {
      out += kReplacement;
      ++index;
      continue;
    }
    out += static_cast<wchar_t>(code);
    index += static_cast<std::size_t>(extra) + 1;
  }
  return out;
}

std::string WideToUtf8(std::wstring_view text) {
  std::string out;
  out.reserve(text.size());
  for (wchar_t wide : text) {
    AppendUtf8(out, static_cast<char32_t>(wide));
  }
  return out;
}

std::wstring ToWide(UINT codePage, std::string_view text) {
  codePage = ResolveCodePage(codePage);
  if (codePage == CP_UTF8) {
    return Utf8ToWide(text);
  }
  std::wstring out;
  out.reserve(text.size());
  std::lock_guard lock(g_tableMutex);
  CodePageTable& table = TableFor(codePage);
  for (std::size_t index = 0; index < text.size(); ++index) {
    const auto byte = static_cast<unsigned char>(text[index]);
    if (byte < 0x80) {
      out += static_cast<wchar_t>(byte);
    } else if (IsDoubleByte(codePage) && IsLeadByte(codePage, byte) && index + 1 < text.size()) {
      const auto code = static_cast<std::uint16_t>(byte << 8 | static_cast<unsigned char>(text[index + 1]));
      out += Lookup(table, codePage, code, true);
      ++index;
    } else {
      out += Lookup(table, codePage, byte, false);
    }
  }
  return out;
}

std::string FromWide(UINT codePage, std::wstring_view text) {
  codePage = ResolveCodePage(codePage);
  if (codePage == CP_UTF8) {
    return WideToUtf8(text);
  }
  std::string out;
  out.reserve(text.size() * 2);
  std::lock_guard lock(g_tableMutex);
  CodePageTable& table = TableFor(codePage);
  for (wchar_t wide : text) {
    if (wide < 0x80) {
      out += static_cast<char>(wide);
      continue;
    }
    BuildReverse(table, codePage);
    const auto found = table.reverse.find(wide);
    if (found == table.reverse.end()) {
      out += '?';
    } else if (found->second > 0xFF) {
      out += static_cast<char>(found->second >> 8);
      out += static_cast<char>(found->second & 0xFF);
    } else {
      out += static_cast<char>(found->second);
    }
  }
  return out;
}

std::string AnsiToUtf8(std::string_view text) {
  for (char c : text) {
    if (static_cast<unsigned char>(c) >= 0x80) {
      return WideToUtf8(ToWide(CP_ACP, text));
    }
  }
  return std::string(text);
}

std::string Utf8ToAnsi(std::string_view text) {
  for (char c : text) {
    if (static_cast<unsigned char>(c) >= 0x80) {
      return FromWide(CP_ACP, Utf8ToWide(text));
    }
  }
  return std::string(text);
}

}  // namespace port::win32

using namespace port::win32;

// --- kernel32 ---------------------------------------------------------------------------

extern "C" {

int MultiByteToWideChar(UINT codePage, DWORD, LPCSTR source, int sourceLength, LPWSTR dest, int destLength) {
  if (source == nullptr || destLength < 0) {
    SetLastError(kErrorInvalidParameter);
    return 0;
  }
  const std::size_t length = sourceLength < 0 ? std::strlen(source) + 1 : static_cast<std::size_t>(sourceLength);
  const std::wstring wide = ToWide(codePage, std::string_view(source, length));
  if (destLength == 0) {
    return static_cast<int>(wide.size());
  }
  if (wide.size() > static_cast<std::size_t>(destLength)) {
    SetLastError(kErrorInsufficientBuffer);
    return 0;
  }
  std::memcpy(dest, wide.data(), wide.size() * sizeof(wchar_t));
  return static_cast<int>(wide.size());
}

int WideCharToMultiByte(UINT codePage, DWORD, LPCWSTR source, int sourceLength, LPSTR dest, int destLength, LPCSTR,
                        LPBOOL usedDefault) {
  if (source == nullptr || destLength < 0) {
    SetLastError(kErrorInvalidParameter);
    return 0;
  }
  const std::size_t length = sourceLength < 0 ? std::wcslen(source) + 1 : static_cast<std::size_t>(sourceLength);
  const std::string narrow = FromWide(codePage, std::wstring_view(source, length));
  if (usedDefault != nullptr) {
    *usedDefault = FALSE;
  }
  if (destLength == 0) {
    return static_cast<int>(narrow.size());
  }
  if (narrow.size() > static_cast<std::size_t>(destLength)) {
    SetLastError(kErrorInsufficientBuffer);
    return 0;
  }
  std::memcpy(dest, narrow.data(), narrow.size());
  return static_cast<int>(narrow.size());
}

UINT GetACP() {
  return AnsiCodePage();
}

BOOL IsDBCSLeadByte(BYTE byte) {
  return IsLeadByte(CP_ACP, byte) ? TRUE : FALSE;
}

BOOL IsDBCSLeadByteEx(UINT codePage, BYTE byte) {
  return IsLeadByte(codePage, byte) ? TRUE : FALSE;
}

int lstrlenA(LPCSTR text) {
  return text != nullptr ? static_cast<int>(std::strlen(text)) : 0;
}

int lstrlenW(LPCWSTR text) {
  return text != nullptr ? static_cast<int>(std::wcslen(text)) : 0;
}

int lstrcmpiA(LPCSTR a, LPCSTR b) {
  // Windows compares with the user locale; ASCII case folding is what the
  // client's uses (file extensions, keywords) need.
  return strcasecmp(a != nullptr ? a : "", b != nullptr ? b : "");
}

LPSTR lstrcpynA(LPSTR dest, LPCSTR source, int length) {
  if (dest == nullptr || length <= 0) {
    return dest;
  }
  int index = 0;
  for (; index < length - 1 && source != nullptr && source[index] != '\0'; ++index) {
    dest[index] = source[index];
  }
  dest[index] = '\0';
  return dest;
}

int MulDiv(int number, int numerator, int denominator) {
  if (denominator == 0) {
    return -1;
  }
  const long long product = static_cast<long long>(number) * numerator;
  // Rounds half away from zero, like Windows.
  const long long half = (denominator < 0 ? -static_cast<long long>(denominator) : denominator) / 2;
  const long long result = ((product < 0) != (denominator < 0)) ? (product - (product < 0 ? half : -half)) / denominator
                                                                 : (product + (product < 0 ? -half : half)) / denominator;
  return result > INT32_MAX || result < INT32_MIN ? -1 : static_cast<int>(result);
}

// --- user32 -----------------------------------------------------------------------------

int wsprintfA(LPSTR buffer, LPCSTR format, ...) {
  // wsprintf writes at most 1024 bytes.
  va_list args;
  va_start(args, format);
  const int written = std::vsnprintf(buffer, 1024, format, args);
  va_end(args);
  return written < 0 ? 0 : written > 1023 ? 1023 : written;
}

LPSTR CharNextExA(WORD codePage, LPCSTR current, DWORD) {
  if (current == nullptr || *current == '\0') {
    return const_cast<LPSTR>(current);
  }
  if (IsLeadByte(codePage, static_cast<BYTE>(*current)) && current[1] != '\0') {
    return const_cast<LPSTR>(current + 2);
  }
  return const_cast<LPSTR>(current + 1);
}

LPSTR CharPrevExA(WORD codePage, LPCSTR start, LPCSTR current, DWORD) {
  if (current <= start) {
    return const_cast<LPSTR>(start);
  }
  // Walk forward from the start so trail bytes are never mistaken for leads.
  LPCSTR previous = start;
  for (LPCSTR walk = start; walk < current;) {
    previous = walk;
    walk = CharNextExA(codePage, walk, 0);
    if (walk == previous) {
      break;
    }
  }
  return const_cast<LPSTR>(previous);
}

// --- MSVC multibyte CRT -------------------------------------------------------------

unsigned char* rodecomp_port_mbsstr(const unsigned char* text, const unsigned char* search) {
  const std::size_t searchLength = std::strlen(reinterpret_cast<const char*>(search));
  if (searchLength == 0) {
    return const_cast<unsigned char*>(text);
  }
  for (const unsigned char* walk = text; *walk != '\0';) {
    if (std::strncmp(reinterpret_cast<const char*>(walk), reinterpret_cast<const char*>(search), searchLength) == 0) {
      return const_cast<unsigned char*>(walk);
    }
    walk += IsLeadByte(CP_ACP, *walk) && walk[1] != '\0' ? 2 : 1;
  }
  return nullptr;
}

int _mbsbtype(const unsigned char* text, std::size_t count) {
  int type = _MBC_SINGLE;
  for (std::size_t index = 0; index <= count; ++index) {
    const unsigned char byte = text[index];
    if (byte == '\0') {
      return _MBC_ILLEGAL;
    }
    if (type == _MBC_LEAD) {
      type = byte >= 0x40 && byte != 0x7F ? _MBC_TRAIL : _MBC_ILLEGAL;
    } else {
      type = IsLeadByte(CP_ACP, byte) ? _MBC_LEAD : _MBC_SINGLE;
    }
  }
  return type;
}

unsigned char* _mbsnbcpy(unsigned char* dest, const unsigned char* source, std::size_t count) {
  std::size_t index = 0;
  while (index < count && source[index] != '\0') {
    if (IsLeadByte(CP_ACP, source[index])) {
      if (index + 1 >= count || source[index + 1] == '\0') {
        break;  // half a character: MSVC stores a terminator instead
      }
      dest[index] = source[index];
      ++index;
    }
    dest[index] = source[index];
    ++index;
  }
  // Pads with zeros like strncpy; no terminator when `count` bytes were copied.
  while (index < count) {
    dest[index++] = '\0';
  }
  return dest;
}

unsigned char* _mbsnbcat(unsigned char* dest, const unsigned char* source, std::size_t count) {
  unsigned char* end = dest + std::strlen(reinterpret_cast<const char*>(dest));
  _mbsnbcpy(end, source, count);
  end[count] = '\0';
  return dest;
}

int _ismbblead(unsigned int byte) {
  return IsLeadByte(CP_ACP, static_cast<BYTE>(byte)) ? 1 : 0;
}

}  // extern "C"

int _setmbcp(int codePage) {
  // The port has one ANSI code page for the whole process (RODECOMP_CODEPAGE);
  // the client sets the one it already uses.
  if (codePage > 3 && static_cast<UINT>(codePage) != AnsiCodePage()) {
    PORT_LOG_WARN("_setmbcp(%d) ignored, the port uses code page %u (RODECOMP_CODEPAGE)", codePage, AnsiCodePage());
  }
  return 0;
}
