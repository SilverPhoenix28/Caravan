// The port never contacts Gravity's or its publishers' servers.
//
// The Korean client builds its server addresses itself
// (Contents/Configuration/ServiceConfiguration.cpp, Client/Mode/LoginMode.cpp:
// "kro-acc1.ragnarok.co.kr:6900", "kro-agency.ragnarok.co.kr:6951", ...) and
// does not use clientinfo.xml for them. Every such name is resolved through
// gethostbyname, which the port intercepts (Windows: the import,
// compat/windows/NetworkImports.cpp; Linux: compat/linux/winsock2.h): names in
// the official domains resolve to the private server configured with
// `--server HOST` / RODECOMP_SERVER (default 127.0.0.1, a local rAthena). Ports
// stay those in the client's strings (6900 for the login server, rAthena's
// default).
#pragma once

#include <string>

namespace port::net {

// True when `name` belongs to an official domain; `replacement` is then the
// host to resolve instead. Logs each redirected name once.
bool RedirectHost(const char* name, std::string& replacement);

}  // namespace port::net
