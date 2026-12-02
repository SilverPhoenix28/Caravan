// Linux: winmm timers, Winsock, shell32/shlwapi, ole32/oleaut32 and iphlpapi.
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#if defined(__APPLE__)
#include <net/if_dl.h>
#else
#include <netpacket/packet.h>
#endif
#include <spawn.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <cwctype>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Win32Internal.h"
#include "iphlpapi.h"
#include "net/ServerRedirect.h"
#include "platform/Log.h"
#include "shellapi.h"
#include "winsock2.h"
#include "platform/NoDestroy.h"

// winsock2.h redirects select() and gethostbyname() for Source/; this file
// needs the real ones.
#undef select
#undef gethostbyname

extern char** environ;

using namespace port::win32;

namespace {

// --- winmm timers ---------------------------------------------------------------------------
// Each timeSetEvent timer is a thread that calls the callback until killed.
struct Timer {
  std::thread thread;
  std::mutex mutex;
  std::condition_variable wake;
  bool stop = false;
};
PORT_NO_DESTROY std::mutex g_timerMutex;
// Process-lifetime state of the shims is allocated once and never destroyed:
// the client's own static destructors (PakRegistry unmapping its GRF view,
// ...) call into the shims after main() returns, in an order C++ leaves
// unspecified across files.
std::map<UINT, std::shared_ptr<Timer>>& Timers() {
  static auto& value = *new std::map<UINT, std::shared_ptr<Timer>>;
  return value;
}
UINT g_nextTimer = 1;

thread_local int t_wsaError = 0;

int WsaFromErrno(int error) {
  switch (error) {
    case 0: return 0;
    case EINTR: return 10004;         // WSAEINTR
    case EBADF: return 10009;         // WSAEBADF
    case EACCES: return 10013;        // WSAEACCES
    case EFAULT: return 10014;        // WSAEFAULT
    case EINVAL: return 10022;        // WSAEINVAL
    case EMFILE: return 10024;        // WSAEMFILE
    case EWOULDBLOCK: return 10035;   // WSAEWOULDBLOCK
    case EINPROGRESS: return 10035;   // a non-blocking connect is WSAEWOULDBLOCK on Windows
    case EALREADY: return 10037;      // WSAEALREADY
    case ENOTSOCK: return 10038;      // WSAENOTSOCK
    case EMSGSIZE: return 10040;      // WSAEMSGSIZE
    case EADDRINUSE: return 10048;    // WSAEADDRINUSE
    case ENETDOWN: return 10050;      // WSAENETDOWN
    case ENETUNREACH: return 10051;   // WSAENETUNREACH
    case ECONNABORTED: return 10053;  // WSAECONNABORTED
    case ECONNRESET: return 10054;    // WSAECONNRESET
    case ENOBUFS: return 10055;       // WSAENOBUFS
    case EISCONN: return 10056;       // WSAEISCONN
    case ENOTCONN: return 10057;      // WSAENOTCONN
    case ETIMEDOUT: return 10060;     // WSAETIMEDOUT
    case ECONNREFUSED: return 10061;  // WSAECONNREFUSED
    case EHOSTUNREACH: return 10065;  // WSAEHOSTUNREACH
    default: return 10000 + error;
  }
}

// Winsock send / recv, reached through GetProcAddress(ws2_32.dll). The
// compat header's inline versions add MSG_NOSIGNAL (a closed peer must not
// raise SIGPIPE).
int PortWs2Send(SOCKET socket, const char* data, int bytes, int flags) {
  t_wsaError = 0;
  return send(socket, data, bytes, flags);
}

int PortWs2Receive(SOCKET socket, char* data, int bytes, int flags) {
  t_wsaError = 0;
  return recv(socket, data, bytes, flags);
}

}  // namespace

FARPROC port::win32::Ws2Procedure(const char* name) {
  if (std::strcmp(name, "send") == 0) {
    return reinterpret_cast<FARPROC>(&PortWs2Send);
  }
  if (std::strcmp(name, "recv") == 0) {
    return reinterpret_cast<FARPROC>(&PortWs2Receive);
  }
  return nullptr;
}

extern "C" {

// --- winmm --------------------------------------------------------------------------------

DWORD timeGetTime() {
  return static_cast<DWORD>(MonotonicMilliseconds());
}

MMRESULT timeBeginPeriod(UINT) {
  return TIMERR_NOERROR;
}

MMRESULT timeEndPeriod(UINT) {
  return TIMERR_NOERROR;
}

MMRESULT timeGetDevCaps(TIMECAPS* caps, UINT size) {
  if (caps == nullptr || size < sizeof(TIMECAPS)) {
    return 97;  // MMSYSERR_INVALPARAM... TIMERR_NOCANDO
  }
  caps->wPeriodMin = 1;
  caps->wPeriodMax = 1000000;
  return TIMERR_NOERROR;
}

MMRESULT timeSetEvent(UINT delay, UINT, LPTIMECALLBACK callback, DWORD_PTR user, UINT flags) {
  if (callback == nullptr) {
    return 0;
  }
  auto timer = std::make_shared<Timer>();
  UINT id;
  {
    std::lock_guard lock(g_timerMutex);
    id = g_nextTimer++;
    Timers()[id] = timer;
  }
  const bool periodic = (flags & TIME_PERIODIC) != 0;
  timer->thread = std::thread([timer, id, delay, callback, user, periodic] {
    std::unique_lock lock(timer->mutex);
    do {
      if (timer->wake.wait_for(lock, std::chrono::milliseconds(delay), [&] { return timer->stop; })) {
        return;
      }
      lock.unlock();
      callback(id, 0, user, 0, 0);
      lock.lock();
    } while (periodic && !timer->stop);
  });
  timer->thread.detach();
  return id;
}

MMRESULT timeKillEvent(UINT timerId) {
  std::shared_ptr<Timer> timer;
  {
    std::lock_guard lock(g_timerMutex);
    const auto found = Timers().find(timerId);
    if (found == Timers().end()) {
      return 97;
    }
    timer = found->second;
    Timers().erase(found);
  }
  {
    std::lock_guard lock(timer->mutex);
    timer->stop = true;
  }
  timer->wake.notify_all();
  return TIMERR_NOERROR;
}

// --- Winsock --------------------------------------------------------------------------------

int WSAStartup(WORD version, LPWSADATA data) {
  if (data != nullptr) {
    std::memset(data, 0, sizeof(*data));
    data->wVersion = version;
    data->wHighVersion = 0x0202;
    std::strcpy(data->szDescription, "WinSock 2.0 (port)");
    std::strcpy(data->szSystemStatus, "Running");
  }
  return 0;
}

int WSACleanup() {
  return 0;
}

int WSAGetLastError() {
  return t_wsaError != 0 ? t_wsaError : WsaFromErrno(errno);
}

void WSASetLastError(int error) {
  t_wsaError = error;
  if (error == 0) {
    errno = 0;
  }
}

int closesocket(SOCKET socket) {
  t_wsaError = 0;
  return close(static_cast<int>(socket)) == 0 ? 0 : SOCKET_ERROR;
}

int ioctlsocket(SOCKET socket, long command, u_long* argument) {
  t_wsaError = 0;
  const int fd = static_cast<int>(socket);
  if (command == static_cast<long>(FIONBIO)) {
    const int flags = fcntl(fd, F_GETFL, 0);
    const int updated = *argument != 0 ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK);
    return flags >= 0 && fcntl(fd, F_SETFL, updated) == 0 ? 0 : SOCKET_ERROR;
  }
  if (command == static_cast<long>(FIONREAD)) {
    int available = 0;
    if (ioctl(fd, FIONREAD, &available) != 0) {
      return SOCKET_ERROR;
    }
    *argument = static_cast<u_long>(available);
    return 0;
  }
  t_wsaError = 10045;  // WSAEOPNOTSUPP
  return SOCKET_ERROR;
}

int rodecomp_port_select(int, fd_set* readable, fd_set* writable, fd_set* failed, timeval* timeout) {
  // Winsock ignores the first argument (the client passes 0); POSIX needs the
  // highest descriptor + 1.
  int highest = -1;
  for (fd_set* set : {readable, writable, failed}) {
    if (set == nullptr) continue;
    for (int fd = 0; fd < FD_SETSIZE; ++fd) {
      if (FD_ISSET(fd, set) && fd > highest) highest = fd;
    }
  }
  t_wsaError = 0;
  return ::select(highest + 1, readable, writable, failed, timeout);
}

struct hostent* rodecomp_port_gethostbyname(const char* name) {
  std::string replacement;
  if (port::net::RedirectHost(name, replacement)) {
    return ::gethostbyname(replacement.c_str());
  }
  return ::gethostbyname(name);
}

// --- iphlpapi -------------------------------------------------------------------------------

DWORD GetAdaptersInfo(PIP_ADAPTER_INFO info, ULONG* size) {
  if (size == nullptr) {
    return ERROR_INVALID_PARAMETER;
  }
  ifaddrs* list = nullptr;
  if (getifaddrs(&list) != 0) {
    return 232;  // ERROR_NO_DATA
  }
  // One adapter per interface with a hardware address (loopback excluded).
  struct Adapter {
    std::string name;
    BYTE mac[6];
    std::string address = "0.0.0.0";
    std::string mask = "0.0.0.0";
  };
  std::vector<Adapter> adapters;
  for (ifaddrs* entry = list; entry != nullptr; entry = entry->ifa_next) {
#if defined(__APPLE__)
    // BSD: link-layer addresses come as AF_LINK / sockaddr_dl.
    if (entry->ifa_addr == nullptr || (entry->ifa_flags & IFF_LOOPBACK) != 0 || entry->ifa_addr->sa_family != AF_LINK) continue;
    const auto* link = reinterpret_cast<const sockaddr_dl*>(entry->ifa_addr);
    if (link->sdl_alen != 6) continue;
    Adapter adapter;
    adapter.name = entry->ifa_name;
    std::memcpy(adapter.mac, LLADDR(link), 6);
#else
    if (entry->ifa_addr == nullptr || (entry->ifa_flags & IFF_LOOPBACK) != 0 || entry->ifa_addr->sa_family != AF_PACKET) continue;
    const auto* link = reinterpret_cast<const sockaddr_ll*>(entry->ifa_addr);
    if (link->sll_halen != 6) continue;
    Adapter adapter;
    adapter.name = entry->ifa_name;
    std::memcpy(adapter.mac, link->sll_addr, 6);
#endif
    adapters.push_back(adapter);
  }
  for (ifaddrs* entry = list; entry != nullptr; entry = entry->ifa_next) {
    if (entry->ifa_addr == nullptr || entry->ifa_addr->sa_family != AF_INET) continue;
    for (Adapter& adapter : adapters) {
      if (adapter.name == entry->ifa_name && adapter.address == "0.0.0.0") {
        char text[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &reinterpret_cast<const sockaddr_in*>(entry->ifa_addr)->sin_addr, text, sizeof(text));
        adapter.address = text;
        if (entry->ifa_netmask != nullptr) {
          inet_ntop(AF_INET, &reinterpret_cast<const sockaddr_in*>(entry->ifa_netmask)->sin_addr, text, sizeof(text));
          adapter.mask = text;
        }
      }
    }
  }
  freeifaddrs(list);
  if (adapters.empty()) {
    return 232;  // ERROR_NO_DATA
  }
  const ULONG needed = static_cast<ULONG>(adapters.size() * sizeof(IP_ADAPTER_INFO));
  if (info == nullptr || *size < needed) {
    *size = needed;
    return ERROR_BUFFER_OVERFLOW;
  }
  std::memset(info, 0, needed);
  for (std::size_t index = 0; index < adapters.size(); ++index) {
    IP_ADAPTER_INFO& out = info[index];
    out.Next = index + 1 < adapters.size() ? &info[index + 1] : nullptr;
    out.ComboIndex = static_cast<DWORD>(index + 1);
    std::strncpy(out.AdapterName, adapters[index].name.c_str(), MAX_ADAPTER_NAME_LENGTH);
    std::strncpy(out.Description, adapters[index].name.c_str(), MAX_ADAPTER_DESCRIPTION_LENGTH);
    out.AddressLength = 6;
    std::memcpy(out.Address, adapters[index].mac, 6);
    out.Index = static_cast<DWORD>(index + 1);
    out.Type = 6;  // MIB_IF_TYPE_ETHERNET
    std::strncpy(out.IpAddressList.IpAddress.String, adapters[index].address.c_str(), 15);
    std::strncpy(out.IpAddressList.IpMask.String, adapters[index].mask.c_str(), 15);
    out.CurrentIpAddress = &out.IpAddressList;
  }
  return NO_ERROR;
}

// --- shell32 / shlwapi ------------------------------------------------------------------------

HINSTANCE ShellExecuteA(HWND, LPCSTR, LPCSTR file, LPCSTR, LPCSTR, int) {
  if (file == nullptr) {
    return reinterpret_cast<HINSTANCE>(static_cast<std::intptr_t>(2));  // SE_ERR_FNF
  }
  // URLs and documents open with the desktop's default handler: open(1) on
  // macOS, xdg-open elsewhere.
  const std::string target = AnsiToUtf8(file);
#if defined(__APPLE__)
  char program[] = "open";
#else
  char program[] = "xdg-open";
#endif
  char* arguments[] = {program, const_cast<char*>(target.c_str()), nullptr};
  pid_t child = 0;
  if (posix_spawnp(&child, program, nullptr, nullptr, arguments, environ) != 0) {
    PORT_LOG_WARN("ShellExecuteA(%s): could not run %s", target.c_str(), program);
    return reinterpret_cast<HINSTANCE>(static_cast<std::intptr_t>(31));  // SE_ERR_NOASSOC
  }
  return reinterpret_cast<HINSTANCE>(static_cast<std::intptr_t>(42));  // > 32: success
}

int SHFileOperationA(LPSHFILEOPSTRUCTA operation) {
  if (operation == nullptr || operation->wFunc != FO_DELETE || operation->pFrom == nullptr) {
    PORT_TODO("SHFileOperationA other than FO_DELETE");
    return 0x7C;  // DE_INVALIDFILES
  }
  // pFrom is a list of paths ending with an empty string; folders are deleted
  // with their contents.
  for (LPCSTR path = operation->pFrom; *path != '\0'; path += std::strlen(path) + 1) {
    const std::string host = HostPath(path);
    std::error_code error;
    std::filesystem::remove_all(host, error);
    if (error) {
      PORT_LOG_WARN("SHFileOperationA: could not delete %s: %s", host.c_str(), error.message().c_str());
    }
  }
  operation->fAnyOperationsAborted = FALSE;
  return 0;
}

LPSTR PathFindExtensionA(LPCSTR path) {
  if (path == nullptr) {
    return nullptr;
  }
  LPCSTR extension = nullptr;
  LPCSTR walk = path;
  for (; *walk != '\0'; ++walk) {
    if (*walk == '\\' || *walk == '/' || *walk == ' ') {
      extension = nullptr;
    } else if (*walk == '.') {
      extension = walk;
    } else if (IsDBCSLeadByte(static_cast<BYTE>(*walk)) && walk[1] != '\0') {
      ++walk;
    }
  }
  return const_cast<LPSTR>(extension != nullptr ? extension : walk);
}

PCWSTR StrStrIW(PCWSTR text, PCWSTR search) {
  if (text == nullptr || search == nullptr) {
    return nullptr;
  }
  const std::size_t length = std::wcslen(search);
  for (PCWSTR walk = text; *walk != L'\0'; ++walk) {
    std::size_t index = 0;
    while (index < length && walk[index] != L'\0' && std::towlower(walk[index]) == std::towlower(search[index])) {
      ++index;
    }
    if (index == length) {
      return walk;
    }
  }
  return length == 0 ? text : nullptr;
}

// --- ole32 / oleaut32 -----------------------------------------------------------------------

HRESULT CoInitialize(LPVOID) {
  return S_OK;
}

void CoUninitialize() {}

// A BSTR is preceded by its length in bytes (32-bit), like on Windows.
BSTR SysAllocStringLen(const WCHAR* text, UINT length) {
  auto* block = static_cast<std::uint32_t*>(std::malloc(sizeof(std::uint32_t) + (static_cast<std::size_t>(length) + 1) * sizeof(WCHAR)));
  if (block == nullptr) {
    return nullptr;
  }
  block[0] = static_cast<std::uint32_t>(length * sizeof(WCHAR));
  auto* string = reinterpret_cast<WCHAR*>(block + 1);
  if (text != nullptr) {
    std::memcpy(string, text, length * sizeof(WCHAR));
  } else {
    std::memset(string, 0, length * sizeof(WCHAR));
  }
  string[length] = L'\0';
  return string;
}

BSTR SysAllocString(const WCHAR* text) {
  return text != nullptr ? SysAllocStringLen(text, static_cast<UINT>(std::wcslen(text))) : nullptr;
}

void SysFreeString(BSTR text) {
  if (text != nullptr) {
    std::free(reinterpret_cast<std::uint32_t*>(text) - 1);
  }
}

}  // extern "C"
