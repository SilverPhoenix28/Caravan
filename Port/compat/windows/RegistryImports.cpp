// Windows: routes the client's registry calls for its own settings to the
// port's store (compat/registry/PortRegistry.h); everything else still goes to
// the real registry.
//
// The client calls RegOpenKeyExA & co. through the import table (the SDK
// declares them __declspec(dllimport), so call sites read the function
// address from the pointer `__imp_RegOpenKeyExA`). This file defines those
// pointers itself, pointing at the wrappers below. The linker then binds the
// client's imports to them and does not take these five symbols from
// advapi32.lib. It is compiled directly into caravan (not into a static
// library) so that it always wins over the import library.
//
// The wrappers reach the real functions through GetProcAddress, never through
// the overridden import pointers.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>

#include "compat/registry/PortRegistry.h"

namespace {

using Handle = port::registry::Handle;

using OpenKeyExA = LSTATUS(WINAPI*)(HKEY, LPCSTR, DWORD, REGSAM, PHKEY);
using CreateKeyExA = LSTATUS(WINAPI*)(HKEY, LPCSTR, DWORD, LPSTR, DWORD, REGSAM, const LPSECURITY_ATTRIBUTES, PHKEY, LPDWORD);
using QueryValueExA = LSTATUS(WINAPI*)(HKEY, LPCSTR, LPDWORD, LPDWORD, LPBYTE, LPDWORD);
using SetValueExA = LSTATUS(WINAPI*)(HKEY, LPCSTR, DWORD, DWORD, const BYTE*, DWORD);
using CloseKey = LSTATUS(WINAPI*)(HKEY);

template <typename Function>
Function Real(const char* name) {
  static HMODULE advapi = LoadLibraryA("advapi32.dll");
  return reinterpret_cast<Function>(reinterpret_cast<void*>(GetProcAddress(advapi, name)));
}

Handle ToHandle(HKEY key) { return reinterpret_cast<Handle>(key); }

LSTATUS WINAPI PortRegOpenKeyExA(HKEY key, LPCSTR subKey, DWORD options, REGSAM access, PHKEY result) {
  if (port::registry::IsPortHandle(ToHandle(key)) || port::registry::Handles(ToHandle(key), subKey)) {
    Handle handle = 0;
    const long status = port::registry::Open(ToHandle(key), subKey, &handle);
    *result = status == port::registry::kSuccess ? reinterpret_cast<HKEY>(handle) : nullptr;
    return status;
  }
  static const auto real = Real<OpenKeyExA>("RegOpenKeyExA");
  return real(key, subKey, options, access, result);
}

LSTATUS WINAPI PortRegCreateKeyExA(HKEY key, LPCSTR subKey, DWORD reserved, LPSTR className, DWORD options, REGSAM access,
                                   const LPSECURITY_ATTRIBUTES security, PHKEY result, LPDWORD disposition) {
  if (port::registry::IsPortHandle(ToHandle(key)) || port::registry::Handles(ToHandle(key), subKey)) {
    Handle handle = 0;
    const long status = port::registry::Open(ToHandle(key), subKey, &handle);
    *result = status == port::registry::kSuccess ? reinterpret_cast<HKEY>(handle) : nullptr;
    if (disposition != nullptr) {
      *disposition = REG_OPENED_EXISTING_KEY;
    }
    return status;
  }
  static const auto real = Real<CreateKeyExA>("RegCreateKeyExA");
  return real(key, subKey, reserved, className, options, access, security, result, disposition);
}

LSTATUS WINAPI PortRegQueryValueExA(HKEY key, LPCSTR name, LPDWORD reserved, LPDWORD type, LPBYTE data, LPDWORD size) {
  if (port::registry::IsPortHandle(ToHandle(key))) {
    std::uint32_t valueType = 0;
    std::uint32_t valueSize = size != nullptr ? *size : 0;
    const long status = port::registry::QueryValue(ToHandle(key), name, &valueType, data, size != nullptr ? &valueSize : nullptr);
    if (type != nullptr && (status == port::registry::kSuccess || status == port::registry::kMoreData)) {
      *type = valueType;
    }
    if (size != nullptr) {
      *size = valueSize;
    }
    return status;
  }
  static const auto real = Real<QueryValueExA>("RegQueryValueExA");
  return real(key, name, reserved, type, data, size);
}

LSTATUS WINAPI PortRegSetValueExA(HKEY key, LPCSTR name, DWORD reserved, DWORD type, const BYTE* data, DWORD size) {
  if (port::registry::IsPortHandle(ToHandle(key))) {
    return port::registry::SetValue(ToHandle(key), name, type, data, size);
  }
  static const auto real = Real<SetValueExA>("RegSetValueExA");
  return real(key, name, reserved, type, data, size);
}

LSTATUS WINAPI PortRegCloseKey(HKEY key) {
  if (port::registry::IsPortHandle(ToHandle(key))) {
    return port::registry::Close(ToHandle(key));
  }
  static const auto real = Real<CloseKey>("RegCloseKey");
  return real(key);
}

}  // namespace

// The import pointers the client's call sites read (see the file comment).
extern "C" {
OpenKeyExA __imp_RegOpenKeyExA = &PortRegOpenKeyExA;
CreateKeyExA __imp_RegCreateKeyExA = &PortRegCreateKeyExA;
QueryValueExA __imp_RegQueryValueExA = &PortRegQueryValueExA;
SetValueExA __imp_RegSetValueExA = &PortRegSetValueExA;
CloseKey __imp_RegCloseKey = &PortRegCloseKey;
}
