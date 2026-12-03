// Windows: DLLs the client loads at run time that the port provides itself.
//
// LoadLibraryA of such a name returns the executable's own module handle; the
// port exports the functions the client looks up (Port/stubs/CurlStub.cpp), so
// the client's GetProcAddress calls resolve inside caravan. FreeLibrary on the
// executable's handle is harmless (the main module is never unloaded).
// All other names go to the real loader (through LoadLibraryExA, which is not
// overridden).
//
// Same technique as RegistryImports.cpp: the client's import pointer
// `__imp_LoadLibraryA` is defined here. Compiled into caravan directly.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstring>

#include "platform/Log.h"

namespace {

using LoadLibraryFunction = HMODULE(WINAPI*)(LPCSTR);

// Modules implemented inside the port, compared case-insensitively.
constexpr const char* kPortModules[] = {"libcurl.dll"};

HMODULE WINAPI PortLoadLibraryA(LPCSTR name) {
  if (name != nullptr) {
    const char* base = name;
    for (const char* c = name; *c != '\0'; ++c) {
      if (*c == '\\' || *c == '/') {
        base = c + 1;
      }
    }
    for (const char* module : kPortModules) {
      if (_stricmp(base, module) == 0) {
        PORT_LOG_DEBUG("LoadLibraryA(%s): provided by the port", name);
        return GetModuleHandleA(nullptr);
      }
    }
  }
  return LoadLibraryExA(name, nullptr, 0);
}

}  // namespace

extern "C" {
LoadLibraryFunction __imp_LoadLibraryA = &PortLoadLibraryA;
}
