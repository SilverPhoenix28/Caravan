// See ServerRedirect.h.
#include "net/ServerRedirect.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <mutex>
#include <set>

#include "platform/Log.h"

namespace port::net {

namespace {

// Domains of the official service (game servers, publisher web services).
constexpr const char* kOfficialDomains[] = {
    "ragnarok.co.kr",
    "gravity.co.kr",
    "onstove.com",
    "gate8.com",
};

bool InDomain(const std::string& name, const std::string& domain) {
  if (name == domain) {
    return true;
  }
  return name.size() > domain.size() && name.compare(name.size() - domain.size(), domain.size(), domain) == 0 &&
         name[name.size() - domain.size() - 1] == '.';
}

std::mutex& ServerMutex() {
  static auto& value = *new std::mutex;
  return value;
}

std::string& DefaultServer() {
  static auto& value = *new std::string("127.0.0.1");
  return value;
}

}  // namespace

std::string ConfiguredServerHost() {
  const char* value = std::getenv("RODECOMP_SERVER");
  std::string server;
  if (value != nullptr && value[0] != '\0') {
    server = value;
  } else {
    std::lock_guard lock(ServerMutex());
    server = DefaultServer();
  }
  // A port is not used here (see the header); accept "host:port" anyway.
  const std::size_t colon = server.rfind(':');
  if (colon != std::string::npos) {
    server.erase(colon);
  }
  return server;
}

bool RedirectHost(const char* name, std::string& replacement) {
  if (name == nullptr) {
    return false;
  }
  std::string lower = name;
  std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  for (const char* domain : kOfficialDomains) {
    if (InDomain(lower, domain)) {
      const std::string server = ConfiguredServerHost();
      replacement = server;
      static std::mutex mutex;
      static std::set<std::string> reported;
      std::lock_guard lock(mutex);
      if (reported.insert(lower).second) {
        PORT_LOG_INFO("Network: %s redirected to %s (the port never contacts official servers; --server or clientinfo.xml sets the target)", name,
                      server.c_str());
      }
      return true;
    }
  }
  return false;
}

void SetDefaultServer(const std::string& host) {
  if (host.empty()) {
    return;
  }
  std::lock_guard lock(ServerMutex());
  DefaultServer() = host;
}

}  // namespace port::net
