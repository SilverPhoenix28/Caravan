// The port never contacts Gravity's or its publishers' servers.
//
// The Korean client builds its server addresses itself
// (Contents/Configuration/ServiceConfiguration.cpp, Client/Mode/LoginMode.cpp:
// "kro-acc1.ragnarok.co.kr:6900", "kro-agency.ragnarok.co.kr:6951", ...) and
// does not use clientinfo.xml for them. Every such name is resolved through
// gethostbyname, which the port intercepts (Windows: the import,
// compat/windows/NetworkImports.cpp; Linux: compat/linux/winsock2.h): names in
// the official domains resolve to the private server configured with
// `--server HOST` / RODECOMP_SERVER (default 127.0.0.1, a local rAthena, or
// clientinfo.xml's server with the CARAVAN_CLIENTINFO capability). Ports stay
// those in the client's strings (6900 for the login server, rAthena's
// default), unless clientinfo.xml names one (features/Features.cpp).
#pragma once

#include <string>

namespace port::net {

// True when `name` belongs to an official domain; `replacement` is then the
// host to resolve instead. Logs each redirected name once.
bool RedirectHost(const char* name, std::string& replacement);

// The server used when neither --server nor RODECOMP_SERVER is given (instead
// of 127.0.0.1): clientinfo.xml's, with the CARAVAN_CLIENTINFO capability.
void SetDefaultServer(const std::string& host);

// The private server's host (--server, RODECOMP_SERVER or the default), without
// a port. The web services use it too (net/HttpClient.h).
std::string ConfiguredServerHost();

}  // namespace port::net
