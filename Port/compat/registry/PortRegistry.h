// The port's own store for the client's registry settings.
//
// The client keeps its options under HKLM\Software\Gravity Soft\<product>
// and HKCU\Software\Gravity\... (resolution, sound, saved account, window
// positions, ...). The port does not use the Windows registry for them:
//  - Linux has none;
//  - on Windows, a 64-bit process sees a different view than the official
//    32-bit client (WOW6432Node), writing HKLM needs administrator rights, and
//    the port should not change the official client's settings.
// Keys under "Software\Gravity" in HKLM / HKCU live in this store instead,
// persisted to a text file (default: rodecomp-registry.txt in the data folder,
// or $RODECOMP_REGISTRY_FILE). Every such key exists implicitly, so the
// client's first-run checks (ReadSetup) pass and missing values fall back to
// the client's defaults. Other keys are not handled here (on Windows they go to
// the real registry, see RegistryImports.cpp).
//
// The functions mirror RegOpenKeyExA / RegCreateKeyExA / RegQueryValueExA /
// RegSetValueExA / RegCloseKey, with Win32 error codes as results.
#pragma once

#include <cstdint>
#include <string>

namespace port::registry {

using Handle = std::uintptr_t;

// Win32 error codes used by the store.
constexpr long kSuccess = 0;              // ERROR_SUCCESS
constexpr long kFileNotFound = 2;         // ERROR_FILE_NOT_FOUND
constexpr long kInvalidHandle = 6;        // ERROR_INVALID_HANDLE
constexpr long kInvalidParameter = 87;    // ERROR_INVALID_PARAMETER
constexpr long kMoreData = 234;           // ERROR_MORE_DATA

// True for handles returned by Open().
bool IsPortHandle(Handle key);

// True when `subKey` under `parent` (a predefined root such as
// HKEY_LOCAL_MACHINE, or a port handle) belongs to the store.
bool Handles(Handle parent, const char* subKey);

long Open(Handle parent, const char* subKey, Handle* result);
long Close(Handle key);
long QueryValue(Handle key, const char* name, std::uint32_t* type, std::uint8_t* data, std::uint32_t* size);
long SetValue(Handle key, const char* name, std::uint32_t type, const std::uint8_t* data, std::uint32_t size);

// Testing: use `path` as the backing file and drop everything loaded so far.
void ResetForTesting(const std::string& path);

}  // namespace port::registry
