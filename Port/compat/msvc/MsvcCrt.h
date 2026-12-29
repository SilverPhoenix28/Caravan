// The parts of the MSVC C runtime that Source/ calls and glibc lacks: the
// "secure" *_s functions, underscore POSIX names, 32-bit time functions and a
// few helpers.
//
// Force-included (through PortPrelude.h) only when the compiler is not MSVC.
// Semantics follow the MSVC documentation where callers could notice the
// difference (truncation with _TRUNCATE, argument order of localtime_s, return
// values of _snprintf). Invalid-parameter handling is simplified: instead of
// calling the invalid parameter handler, the destination is emptied and an
// error code returned.
#pragma once

#if !defined(_MSC_VER) && defined(__cplusplus)

#include <cerrno>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <random>
#include <cwchar>
#include <cwctype>
#include <string>

#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "platform/Log.h"

typedef int errno_t;
typedef std::int32_t __time32_t;
typedef std::int64_t __time64_t;

#define _TRUNCATE (static_cast<std::size_t>(-1))
#define STRUNCATE 80
#define _countof(array) (sizeof(array) / sizeof((array)[0]))

namespace rodecomp_port_crt {

// Copies at most `count` characters of `source` into `dest` (size `size`,
// including the terminator). Shared by strncpy_s / strcpy_s / wcscpy_s.
template <class Char>
inline errno_t CopyString(Char* dest, std::size_t size, const Char* source, std::size_t count) {
  if (dest == nullptr || size == 0) {
    return EINVAL;
  }
  if (source == nullptr) {
    dest[0] = 0;
    return EINVAL;
  }
  std::size_t length = 0;
  while (length < count && source[length] != 0) {
    ++length;
  }
  if (length >= size) {
    if (count == _TRUNCATE) {
      std::memcpy(dest, source, (size - 1) * sizeof(Char));
      dest[size - 1] = 0;
      return STRUNCATE;
    }
    dest[0] = 0;
    return ERANGE;
  }
  std::memcpy(dest, source, length * sizeof(Char));
  dest[length] = 0;
  return 0;
}

// MSVC printf size prefixes glibc does not know: I64 (64-bit), I32 (32-bit)
// and I (pointer-sized). glibc reads "I" as a flag (locale digits) and the
// "64" after it as a field width, so "%I64d" printed the value padded and a
// literal "d" (HP / SP shown as "3164%d"-like text). Returns `format` itself
// when there is nothing to rewrite, else a rewritten copy in `storage`.
inline const char* TranslateFormat(const char* format, std::string& storage) {
  if (std::strchr(format, 'I') == nullptr) {
    return format;
  }
  storage.clear();
  bool changed = false;
  for (const char* cursor = format; *cursor != 0;) {
    if (*cursor != '%') {
      storage += *cursor++;
      continue;
    }
    storage += *cursor++;
    if (*cursor == '%') {
      storage += *cursor++;
      continue;
    }
    // Flags, width (also *), precision.
    while (*cursor != 0 && std::strchr("-+ #0123456789.*", *cursor) != nullptr) {
      storage += *cursor++;
    }
    if (*cursor == 'I') {
      changed = true;
      if (cursor[1] == '6' && cursor[2] == '4') {
        storage += "ll";
        cursor += 3;
      } else if (cursor[1] == '3' && cursor[2] == '2') {
        cursor += 3;
      } else {
        storage += 'z';
        cursor += 1;
      }
    }
  }
  return changed ? storage.c_str() : format;
}

// MSVC _vsnprintf_s: writes at most min(count, size - 1) characters, always
// terminates, returns -1 on truncation.
inline int FormatTruncating(char* dest, std::size_t size, std::size_t count, const char* format, std::va_list args) {
  if (dest == nullptr || size == 0 || format == nullptr) {
    return -1;
  }
  std::string translated;
  format = TranslateFormat(format, translated);
  std::size_t limit = size;
  if (count != _TRUNCATE && count + 1 < limit) {
    limit = count + 1;
  }
  const int written = std::vsnprintf(dest, limit, format, args);
  if (written < 0 || static_cast<std::size_t>(written) >= limit) {
    if (count == _TRUNCATE || count + 1 <= size) {
      return -1;
    }
    dest[0] = 0;
    return -1;
  }
  return written;
}

}  // namespace rodecomp_port_crt

// --- strings ---------------------------------------------------------------------
inline errno_t strcpy_s(char* dest, std::size_t size, const char* source) {
  return rodecomp_port_crt::CopyString(dest, size, source, static_cast<std::size_t>(-2));
}
template <std::size_t N>
inline errno_t strcpy_s(char (&dest)[N], const char* source) {
  return strcpy_s(dest, N, source);
}
inline errno_t strncpy_s(char* dest, std::size_t size, const char* source, std::size_t count) {
  return rodecomp_port_crt::CopyString(dest, size, source, count);
}
template <std::size_t N>
inline errno_t strncpy_s(char (&dest)[N], const char* source, std::size_t count) {
  return strncpy_s(dest, N, source, count);
}
inline errno_t wcscpy_s(wchar_t* dest, std::size_t size, const wchar_t* source) {
  return rodecomp_port_crt::CopyString(dest, size, source, static_cast<std::size_t>(-2));
}
template <std::size_t N>
inline errno_t wcscpy_s(wchar_t (&dest)[N], const wchar_t* source) {
  return wcscpy_s(dest, N, source);
}
inline errno_t memcpy_s(void* dest, std::size_t size, const void* source, std::size_t count) {
  if (count == 0) {
    return 0;
  }
  if (dest == nullptr || source == nullptr || size < count) {
    if (dest != nullptr) {
      std::memset(dest, 0, size);
    }
    return dest == nullptr || source == nullptr ? EINVAL : ERANGE;
  }
  std::memcpy(dest, source, count);
  return 0;
}
inline std::size_t strnlen_s(const char* text, std::size_t size) {
  return text == nullptr ? 0 : strnlen(text, size);
}
inline int _stricmp(const char* a, const char* b) {
  return strcasecmp(a, b);
}
inline int _strnicmp(const char* a, const char* b, std::size_t count) {
  return strncasecmp(a, b, count);
}
inline char* _strlwr(char* text) {
  for (char* p = text; *p != 0; ++p) {
    *p = static_cast<char>(std::tolower(static_cast<unsigned char>(*p)));
  }
  return text;
}
inline errno_t _strlwr_s(char* text, std::size_t size) {
  if (text == nullptr || strnlen(text, size) == size) {
    return EINVAL;
  }
  _strlwr(text);
  return 0;
}
template <std::size_t N>
inline errno_t _strlwr_s(char (&text)[N]) {
  return _strlwr_s(text, N);
}
inline errno_t _wcslwr_s(wchar_t* text, std::size_t size) {
  if (text == nullptr) {
    return EINVAL;
  }
  for (std::size_t i = 0; i < size && text[i] != 0; ++i) {
    text[i] = static_cast<wchar_t>(std::towlower(static_cast<std::wint_t>(text[i])));
  }
  return 0;
}
template <std::size_t N>
inline errno_t _wcslwr_s(wchar_t (&text)[N]) {
  return _wcslwr_s(text, N);
}

// --- formatted output ----------------------------------------------------------
inline int vsprintf_s(char* dest, std::size_t size, const char* format, std::va_list args) {
  return rodecomp_port_crt::FormatTruncating(dest, size, _TRUNCATE, format, args);
}
inline int vsnprintf_s(char* dest, std::size_t size, std::size_t count, const char* format, std::va_list args) {
  return rodecomp_port_crt::FormatTruncating(dest, size, count, format, args);
}
inline int _vsnprintf_s(char* dest, std::size_t size, std::size_t count, const char* format, std::va_list args) {
  return rodecomp_port_crt::FormatTruncating(dest, size, count, format, args);
}
inline int sprintf_s(char* dest, std::size_t size, const char* format, ...) {
  std::va_list args;
  va_start(args, format);
  const int result = vsprintf_s(dest, size, format, args);
  va_end(args);
  return result;
}
template <std::size_t N>
inline int sprintf_s(char (&dest)[N], const char* format, ...) {
  std::va_list args;
  va_start(args, format);
  const int result = vsprintf_s(dest, N, format, args);
  va_end(args);
  return result;
}
inline int _snprintf_s(char* dest, std::size_t size, std::size_t count, const char* format, ...) {
  std::va_list args;
  va_start(args, format);
  const int result = _vsnprintf_s(dest, size, count, format, args);
  va_end(args);
  return result;
}
template <std::size_t N>
inline int _snprintf_s(char (&dest)[N], std::size_t count, const char* format, ...) {
  std::va_list args;
  va_start(args, format);
  const int result = _vsnprintf_s(dest, N, count, format, args);
  va_end(args);
  return result;
}
template <std::size_t N>
inline int _vsnprintf_s(char (&dest)[N], std::size_t count, const char* format, std::va_list args) {
  return _vsnprintf_s(static_cast<char*>(dest), N, count, format, args);
}
// _snprintf / _vsnprintf: like snprintf, but -1 when the output did not fit.
inline int _vsnprintf(char* dest, std::size_t count, const char* format, std::va_list args) {
  std::string translated;
  format = rodecomp_port_crt::TranslateFormat(format, translated);
  const int written = std::vsnprintf(dest, count, format, args);
  return written >= 0 && static_cast<std::size_t>(written) < count ? written : -1;
}
inline int _snprintf(char* dest, std::size_t count, const char* format, ...) {
  std::va_list args;
  va_start(args, format);
  const int result = _vsnprintf(dest, count, format, args);
  va_end(args);
  return result;
}

// __min / __max are macros in MSVC's <stdlib.h>; as functions here, because
// libstdc++ and libc++ use the names internally.
template <class Left, class Right>
constexpr std::common_type_t<Left, Right> __min(Left left, Right right) {
  return left < right ? left : right;
}
template <class Left, class Right>
constexpr std::common_type_t<Left, Right> __max(Left left, Right right) {
  return left > right ? left : right;
}

// --- number conversion -------------------------------------------------------
inline char* _i64toa(std::int64_t value, char* buffer, int radix) {
  char digits[72];
  int length = 0;
  const bool negative = radix == 10 && value < 0;
  unsigned long long magnitude = negative ? 0ull - static_cast<unsigned long long>(value) : static_cast<unsigned long long>(value);
  do {
    const int digit = static_cast<int>(magnitude % static_cast<unsigned>(radix));
    digits[length++] = static_cast<char>(digit < 10 ? '0' + digit : 'a' + digit - 10);
    magnitude /= static_cast<unsigned>(radix);
  } while (magnitude != 0);
  char* out = buffer;
  if (negative) {
    *out++ = '-';
  }
  while (length > 0) {
    *out++ = digits[--length];
  }
  *out = 0;
  return buffer;
}
inline char* _itoa(int value, char* buffer, int radix) {
  // MSVC _itoa prints negative numbers in non-decimal radixes as unsigned 32-bit.
  if (radix != 10 && value < 0) {
    return _i64toa(static_cast<std::int64_t>(static_cast<unsigned int>(value)), buffer, radix);
  }
  return _i64toa(value, buffer, radix);
}
inline char* _ltoa(__int32 value, char* buffer, int radix) {  // long is 32-bit on MSVC
  return _itoa(value, buffer, radix);
}
// MSVC returns __int64, which is std::int64_t there; keep that type so overloads
// on std::int64_t and std::min/max with std::int64_t still resolve.
inline std::int64_t _atoi64(const char* text) {
  return static_cast<std::int64_t>(std::strtoll(text, nullptr, 10));
}
inline unsigned int _rotl(unsigned int value, int shift) {
  shift &= 31;
  return shift == 0 ? value : (value << shift) | (value >> (32 - shift));
}
// The GPak RC6 decryptor (rodecomp sync up to c27a36f03) rotates right too.
inline unsigned int _rotr(unsigned int value, int shift) {
  shift &= 31;
  return shift == 0 ? value : (value >> shift) | (value << (32 - shift));
}

// --- files and directories (paths are normalised by the platform layer in phase 3) --
inline int _access(const char* path, int mode) {
  return access(path, mode);
}
inline errno_t _access_s(const char* path, int mode) {
  return access(path, mode) == 0 ? 0 : errno;
}
inline int _mkdir(const char* path) {
  return mkdir(path, 0755);
}
inline int _rmdir(const char* path) {
  return rmdir(path);
}
inline int _unlink(const char* path) {
  return unlink(path);
}
inline int _chmod(const char* path, int mode) {
  return chmod(path, static_cast<mode_t>(mode));
}
inline errno_t fopen_s(std::FILE** file, const char* path, const char* mode) {
  if (file == nullptr) {
    return EINVAL;
  }
  *file = std::fopen(path, mode);
  return *file != nullptr ? 0 : errno;
}
// Wide paths: converted as UTF-32 -> UTF-8 (wchar_t is 32-bit on Linux).
std::FILE* _wfopen(const wchar_t* path, const wchar_t* mode);

void _splitpath(const char* path, char* drive, char* dir, char* fname, char* ext);
errno_t _splitpath_s(const char* path, char* drive, std::size_t driveSize, char* dir, std::size_t dirSize, char* fname,
                     std::size_t fnameSize, char* ext, std::size_t extSize);

// File permission bits of <sys/stat.h> under their MSVC names.
#define _S_IREAD S_IRUSR
#define _S_IWRITE S_IWUSR

// --- memory --------------------------------------------------------------------
// Twice the requested size: the client sizes some _malloca buffers for 2-byte
// WCHARs (Render/Text/TextContext.cpp allocates 2 * bytes for
// MultiByteToWideChar), and wchar_t is 4 bytes on Linux. Harmless for the
// other uses (packet and string buffers).
#define _malloca(size) std::malloc((size) * (sizeof(wchar_t) / 2))
#define _freea(pointer) std::free(pointer)
#define _errno() (&errno)

// --- 32-bit time functions --------------------------------------------------------
inline __time32_t _time32(__time32_t* out) {
  const __time32_t now = static_cast<__time32_t>(std::time(nullptr));
  if (out != nullptr) {
    *out = now;
  }
  return now;
}
inline std::tm* _localtime32(const __time32_t* time) {
  thread_local std::tm result;
  const std::time_t value = *time;
  return localtime_r(&value, &result);
}
inline __time32_t _mktime32(std::tm* time) {
  return static_cast<__time32_t>(std::mktime(time));
}
inline double _difftime32(__time32_t end, __time32_t start) {
  return static_cast<double>(end) - static_cast<double>(start);
}
inline char* _ctime32(const __time32_t* time) {
  thread_local char buffer[32];
  const std::time_t value = *time;
  return ctime_r(&value, buffer);
}
// MSVC order: destination first.
inline errno_t localtime_s(std::tm* result, const std::time_t* time) {
  return localtime_r(time, result) != nullptr ? 0 : EINVAL;
}

inline errno_t _localtime32_s(std::tm* result, const __time32_t* time) {
  const std::time_t value = *time;
  return localtime_r(&value, result) != nullptr ? 0 : EINVAL;
}
inline errno_t _gmtime32_s(std::tm* result, const __time32_t* time) {
  const std::time_t value = *time;
  return gmtime_r(&value, result) != nullptr ? 0 : EINVAL;
}
inline errno_t asctime_s(char* buffer, std::size_t size, const std::tm* time) {
  char text[32];
  if (asctime_r(time, text) == nullptr || std::strlen(text) >= size) {
    return EINVAL;
  }
  std::strcpy(buffer, text);
  return 0;
}

// --- CRT internals that the decompiled code calls directly ------------------------
// These are what the MSVC headers expand inline functions into; the original
// binary calls them, so the decompilation does too.
typedef void* _locale_t;
inline int _vsnprintf_s_l(char* dest, std::size_t size, std::size_t count, const char* format, _locale_t, std::va_list args) {
  return _vsnprintf_s(dest, size, count, format, args);
}
// Utility/Text/GuidParse.cpp: sscanf_s with numeric conversions only, so plain
// vsscanf behaves the same (no %s / %c buffer-size arguments are involved).
#define _CRT_INTERNAL_LOCAL_SCANF_OPTIONS 0ull
#define _CRT_INTERNAL_SCANF_SECURECRT 1ull
inline int __stdio_common_vsscanf(unsigned long long, const char* text, std::size_t, const char* format, _locale_t,
                                  std::va_list args) {
  return std::vsscanf(text, format, args);
}
// MSVC's invalid-parameter and /GS range-check failures end the process.
[[noreturn]] inline void _invalid_parameter_noinfo() {
  PORT_LOG_ERROR("CRT invalid parameter (_invalid_parameter_noinfo)");
  std::abort();
}
[[noreturn]] inline void __report_rangecheckfailure() {
  PORT_LOG_ERROR("CRT range check failure (__report_rangecheckfailure)");
  std::abort();
}
// Client/Mode/LoginMode.cpp calls the STL's internal random source directly.
namespace std {
inline unsigned int _Random_device() {
  return std::random_device{}();
}
// Client/Mode/GameModePackets.cpp compares two map names with the function
// behind std::string's operator==.
template <class Traits>
constexpr bool _Traits_equal(const typename Traits::char_type* left, std::size_t leftSize, const typename Traits::char_type* right,
                             std::size_t rightSize) noexcept {
  return leftSize == rightSize && Traits::compare(left, right, leftSize) == 0;
}
}  // namespace std
// Byte-order intrinsics (<stdlib.h> on MSVC).
inline unsigned short _byteswap_ushort(unsigned short value) {
  return __builtin_bswap16(value);
}
inline unsigned int _byteswap_ulong(unsigned int value) {
  return __builtin_bswap32(value);
}
inline unsigned long long _byteswap_uint64(unsigned long long value) {
  return __builtin_bswap64(value);
}
// Interlocked intrinsics (<intrin.h>) on 32-bit values.
inline long _InterlockedIncrement(long volatile* value) {
  return __atomic_add_fetch(value, 1, __ATOMIC_SEQ_CST);
}
inline long _InterlockedDecrement(long volatile* value) {
  return __atomic_sub_fetch(value, 1, __ATOMIC_SEQ_CST);
}

// --- process / locale / floating point (implemented in Port/compat) -------------
int _spawnl(int mode, const char* path, const char* arg0, ...);
#define _P_WAIT 0
#define _P_NOWAIT 1
int _setmbcp(int codepage);
// Launcher.cpp sets x87 precision to 24 bits (_PC_24). x86-64 does float math
// in SSE registers at the declared precision, so there is nothing to change.
#define _PC_24 0x00020000
#define _MCW_PC 0x00030000
inline unsigned int _controlfp(unsigned int, unsigned int) {
  return 0;
}

#endif
