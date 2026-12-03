// Windows: the client's gethostbyname import, so names of the official servers
// resolve to the configured private server (net/ServerRedirect.h).
//
// Like RegistryImports.cpp, this defines the import pointer the client's call
// sites read (`__imp_gethostbyname`) and is compiled directly into caravan so
// it wins over ws2_32.lib. The real function is reached through
// GetProcAddress.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <windows.h>

#include <string>

#include "net/ServerRedirect.h"

namespace {

using GetHostByName = hostent*(WSAAPI*)(const char*);

GetHostByName RealGetHostByName() {
  static const GetHostByName real = reinterpret_cast<GetHostByName>(
      reinterpret_cast<void*>(GetProcAddress(LoadLibraryA("ws2_32.dll"), "gethostbyname")));
  return real;
}

hostent* WSAAPI PortGetHostByName(const char* name) {
  std::string replacement;
  if (port::net::RedirectHost(name, replacement)) {
    return RealGetHostByName()(replacement.c_str());
  }
  return RealGetHostByName()(name);
}

}  // namespace

extern "C" {
GetHostByName __imp_gethostbyname = &PortGetHostByName;
}
