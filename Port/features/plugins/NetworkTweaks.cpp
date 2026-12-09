// CARAVAN_NETWORK_TWEAKS, after the NetworkTweaks plugin of rodecomp-plugins:
// - NoNagle (default on): TCP_NODELAY on every login / char / map server
//   socket, so small packets go out at once. Set in CConnection::Connect's
//   hook (CaravanRedirectConnection, Features.cpp), after the socket is
//   created and before connect(); the plugin sets it after.
// - Proxy (default off): every connection goes to the login server's
//   address, with the port the client would use: for proxies, VPNs, or
//   servers that send their LAN address for the char and map servers. The
//   login server here is the private server the port connects to
//   (net/ServerRedirect: --server, RODECOMP_SERVER or clientinfo.xml's), so
//   this can never reach an official server either (AGENTS.md hard rule 4).
// - SendMD5Hash (default off): CLoginMode::SendExecutableDigest sends packet
//   0x204 only on Indonesia and Korea Sakray, and then with hardcoded digests;
//   with this on it always sends the MD5 of the running executable (Caravan's
//   own binary, so a server that checks client hashes must list Caravan's).
// - PacketKeys (default empty): "seed, multiplier, increment" in hex. The
//   client XORs each packet id it sends with an LCG
//   (CReassemblyPacketImpl::Notify); its resets zero the three values, so ids
//   go out unchanged. With keys set, each reset loads them instead, as older
//   clients did and servers with packet obfuscation expect (WARP
//   CustomEncKeys).
#include "features/CaravanHooks.h"
#include "features/plugins/PluginHooks.h"

#if defined(CARAVAN_NETWORK_TWEAKS)
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "CaravanNetworkTweaks.h"
#include "Client/Application/Launcher.h"
#include "Network/Connection/Connection.h"
#include "Network/Packets/PacketId.h"
#include "Utility/Hash/Md5State.h"
#include "features/BuiltInSettings.h"
#include "net/ServerRedirect.h"
#include "platform/Log.h"

namespace {

struct Settings {
  bool noNagle = true;
  bool proxy = false;
  bool sendMd5Hash = false;
  bool packetKeys = false;
  unsigned int keys[3] = {};
};

// "seed, multiplier, increment" in hex (0x optional); false unless exactly
// three values.
bool ParseKeys(const std::string& text, unsigned int (&keys)[3]) {
  const char* cursor = text.c_str();
  for (unsigned int& key : keys) {
    while (*cursor == ' ' || *cursor == ',') {
      ++cursor;
    }
    char* end = nullptr;
    key = static_cast<unsigned int>(std::strtoul(cursor, &end, 16));
    if (end == cursor) {
      return false;
    }
    cursor = end;
  }
  while (*cursor == ' ') {
    ++cursor;
  }
  return *cursor == '\0';
}

const Settings& Get() {
  static const Settings settings = [] {
    const auto values = CARAVAN_BUILT_IN_SETTINGS(NetworkTweaks);
    Settings result;
    result.noNagle = caravan::PluginSettingBool(values, "NoNagle", true);
    result.proxy = caravan::PluginSettingBool(values, "Proxy", false);
    result.sendMd5Hash = caravan::PluginSettingBool(values, "SendMD5Hash", false);
    const std::string keys = caravan::PluginSettingString(values, "PacketKeys", "");
    if (!keys.empty()) {
      result.packetKeys = ParseKeys(keys, result.keys);
      if (!result.packetKeys) {
        PORT_LOG_WARN("NetworkTweaks: PacketKeys \"%s\" is not three hex numbers; packet ids stay unencrypted",
                      keys.c_str());
      }
    }
    return result;
  }();
  return settings;
}

// The private server's IPv4 address in network order, 0 if it does not
// resolve. Resolved once: the server does not change while the client runs.
std::uint32_t LoginServerAddress() {
  static const std::uint32_t address = [] {
    const std::string host = port::net::ConfiguredServerHost();
    std::uint32_t result = inet_addr(host.c_str());
    if (result == INADDR_NONE) {
      const hostent* entry = gethostbyname(host.c_str());
      result = entry != nullptr && entry->h_addr_list[0] != nullptr
                   ? *reinterpret_cast<const std::uint32_t*>(entry->h_addr_list[0])
                   : 0;
    }
    if (result == 0 || result == INADDR_NONE) {
      PORT_LOG_WARN("NetworkTweaks: Proxy: cannot resolve the server \"%s\"; connections keep their addresses",
                    host.c_str());
      return std::uint32_t{0};
    }
    return result;
  }();
  return address;
}

}  // namespace

void caravan::NetworkTweaksConnecting(sockaddr_in* address, std::uintptr_t socket) {
  const Settings& settings = Get();
  if (settings.proxy && address != nullptr) {
    if (const std::uint32_t server = LoginServerAddress()) {
      address->sin_addr.s_addr = server;
    }
  }
  if (settings.noNagle) {
    const int noDelay = 1;
#if defined(_WIN32)
    setsockopt(static_cast<SOCKET>(socket), IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay),
               sizeof(noDelay));
#else
    ::setsockopt(static_cast<int>(socket), IPPROTO_TCP, TCP_NODELAY, &noDelay, sizeof(noDelay));
#endif
  }
}

bool CaravanSendExecutableDigest() {
  if (!Get().sendMd5Hash) {
    return false;
  }
#pragma pack(push, 1)
  struct ExecutableDigestPacket {
    std::int16_t id;
    unsigned char digest[16];
  };
#pragma pack(pop)
  static_assert(sizeof(ExecutableDigestPacket) == 18);

  char filename[MAX_PATH];
  GetModuleFileNameA(g_instance, filename, MAX_PATH);
  FILE* file = std::fopen(filename, "rb");
  if (file == nullptr) {
    PORT_LOG_WARN("NetworkTweaks: SendMD5Hash: cannot read %s", filename);
    return true;
  }
  MD5State md5;
  md5.Init();
  unsigned char buffer[4096];
  for (std::size_t bytes; (bytes = std::fread(buffer, 1, sizeof(buffer), file)) != 0;) {
    md5.Append(buffer, static_cast<int>(bytes));
  }
  std::fclose(file);

  ExecutableDigestPacket packet;
  packet.id = ID_CA_EXE_HASHCHECK;
  md5.Finish(packet.digest);
  GetRagConnection().Send(GetRagConnection().GetPacketSize(packet.id), &packet);
  return true;
}

void CaravanPacketKeys(unsigned int* seed, unsigned int* multiplier, unsigned int* increment) {
  const Settings& settings = Get();
  if (settings.packetKeys) {
    *seed = settings.keys[0];
    *multiplier = settings.keys[1];
    *increment = settings.keys[2];
  }
}

#else

void caravan::NetworkTweaksConnecting(sockaddr_in*, std::uintptr_t) {}

bool CaravanSendExecutableDigest() {
  return false;
}

void CaravanPacketKeys(unsigned int*, unsigned int*, unsigned int*) {}

#endif
