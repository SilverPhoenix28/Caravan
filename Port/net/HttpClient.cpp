// See HttpClient.h.
#include "net/HttpClient.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <set>

#include "net/ServerRedirect.h"
#include "platform/Log.h"

#if defined(_WIN32)
#if !defined(NOMINMAX)
#define NOMINMAX
#endif
#if !defined(WIN32_LEAN_AND_MEAN)
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#endif

namespace port::net {

namespace {

constexpr std::uint16_t kDefaultWebPort = 8888;  // rAthena's web-server

#if defined(_WIN32)
using Socket = SOCKET;
constexpr Socket kNoSocket = INVALID_SOCKET;
void CloseSocket(Socket socket) { closesocket(socket); }
int PollSockets(WSAPOLLFD* fds, int timeoutMs) { return WSAPoll(fds, 1, timeoutMs); }
using PollFd = WSAPOLLFD;
bool ConnectInProgress() { return WSAGetLastError() == WSAEWOULDBLOCK; }
bool Interrupted() { return false; }

// The client calls WSAStartup itself, but the async work that posts forms
// can run before it, and the tests have no client at all. Winsock counts
// the calls, so one more (never balanced, like the client's) is harmless.
void EnsureWinsock() {
  static const bool started = [] {
    WSADATA data;
    return WSAStartup(MAKEWORD(2, 2), &data) == 0;
  }();
  (void)started;
}
#else
using Socket = int;
constexpr Socket kNoSocket = -1;
void CloseSocket(Socket socket) { close(socket); }
using PollFd = pollfd;
int PollSockets(pollfd* fds, int timeoutMs) { return poll(fds, 1, timeoutMs); }
bool ConnectInProgress() { return errno == EINPROGRESS; }
bool Interrupted() { return errno == EINTR; }
void EnsureWinsock() {}
#endif

bool SetNonBlocking(Socket socket) {
#if defined(_WIN32)
  u_long enabled = 1;
  return ioctlsocket(socket, FIONBIO, &enabled) == 0;
#else
  const int flags = fcntl(socket, F_GETFL, 0);
  return flags >= 0 && fcntl(socket, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

bool EqualsIgnoreCase(std::string_view a, std::string_view b) {
  return a.size() == b.size() &&
         std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) { return std::tolower(x) == std::tolower(y); });
}

std::string_view Trim(std::string_view text) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
    text.remove_prefix(1);
  }
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r')) {
    text.remove_suffix(1);
  }
  return text;
}

bool ParsePort(std::string_view text, std::uint16_t& port) {
  if (text.empty() || text.size() > 5) {
    return false;
  }
  unsigned value = 0;
  for (char c : text) {
    if (c < '0' || c > '9') {
      return false;
    }
    value = value * 10 + static_cast<unsigned>(c - '0');
  }
  if (value == 0 || value > 65535) {
    return false;
  }
  port = static_cast<std::uint16_t>(value);
  return true;
}

// "host", "host:port", "[v6]" or "[v6]:port".
bool ParseAuthority(std::string_view authority, std::string& host, std::uint16_t& port) {
  if (authority.empty()) {
    return false;
  }
  std::string_view portText;
  if (authority.front() == '[') {
    const std::size_t close = authority.find(']');
    if (close == std::string_view::npos) {
      return false;
    }
    host = std::string(authority.substr(1, close - 1));
    std::string_view rest = authority.substr(close + 1);
    if (!rest.empty()) {
      if (rest.front() != ':') {
        return false;
      }
      portText = rest.substr(1);
    }
  } else {
    const std::size_t colon = authority.rfind(':');
    host = std::string(authority.substr(0, colon));
    if (colon != std::string_view::npos) {
      portText = authority.substr(colon + 1);
    }
  }
  if (host.empty()) {
    return false;
  }
  return portText.empty() || ParsePort(portText, port);
}

std::string HostHeader(const HttpTarget& target) {
  std::string host = target.host.find(':') != std::string::npos ? "[" + target.host + "]" : target.host;
  if (target.port != 80) {
    host += ':' + std::to_string(target.port);
  }
  return host;
}

int RemainingMs(std::chrono::steady_clock::time_point deadline, bool limited) {
  if (!limited) {
    return -1;
  }
  const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
  return left > 0 ? static_cast<int>(left) : 0;
}

// Waits until `socket` is readable or writable. Returns false on timeout or
// error (`timedOut` tells which).
bool WaitFor(Socket socket, bool write, int timeoutMs, bool& timedOut) {
  timedOut = false;
  for (;;) {
    PollFd fd{};
    fd.fd = socket;
    fd.events = write ? POLLOUT : POLLIN;
    const int result = PollSockets(&fd, timeoutMs);
    if (result > 0) {
      return true;
    }
    if (result == 0) {
      timedOut = true;
      return false;
    }
    if (!Interrupted()) {
      return false;
    }
  }
}

// Connects to the first address of `target` that answers in time.
HttpError Connect(const HttpTarget& target, int timeoutMs, Socket& out) {
  addrinfo hints{};
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  hints.ai_protocol = IPPROTO_TCP;
  addrinfo* addresses = nullptr;
  const std::string service = std::to_string(target.port);
  if (getaddrinfo(target.host.c_str(), service.c_str(), &hints, &addresses) != 0 || addresses == nullptr) {
    return HttpError::Resolve;
  }
  HttpError error = HttpError::Connect;
  for (addrinfo* address = addresses; address != nullptr; address = address->ai_next) {
    Socket socket = ::socket(address->ai_family, address->ai_socktype, address->ai_protocol);
    if (socket == kNoSocket) {
      continue;
    }
    if (!SetNonBlocking(socket)) {
      CloseSocket(socket);
      continue;
    }
    if (::connect(socket, address->ai_addr, static_cast<int>(address->ai_addrlen)) == 0) {
      out = socket;
      error = HttpError::None;
      break;
    }
    if (ConnectInProgress()) {
      bool timedOut = false;
      if (WaitFor(socket, true, timeoutMs > 0 ? timeoutMs : -1, timedOut)) {
        int socketError = 0;
        socklen_t length = sizeof(socketError);
        if (getsockopt(socket, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&socketError), &length) == 0 && socketError == 0) {
          out = socket;
          error = HttpError::None;
          break;
        }
      } else if (timedOut) {
        error = HttpError::Timeout;
      }
    }
    CloseSocket(socket);
  }
  freeaddrinfo(addresses);
  return error;
}

HttpError SendAll(Socket socket, std::string_view data, std::chrono::steady_clock::time_point deadline, bool limited) {
  while (!data.empty()) {
    bool timedOut = false;
    if (!WaitFor(socket, true, RemainingMs(deadline, limited), timedOut)) {
      return timedOut ? HttpError::Timeout : HttpError::Send;
    }
    const int chunk = static_cast<int>(std::min<std::size_t>(data.size(), 64 * 1024));
#if defined(MSG_NOSIGNAL)
    const auto sent = ::send(socket, data.data(), chunk, MSG_NOSIGNAL);
#else
    const auto sent = ::send(socket, data.data(), chunk, 0);
#endif
    if (sent <= 0) {
      return HttpError::Send;
    }
    data.remove_prefix(static_cast<std::size_t>(sent));
  }
  return HttpError::None;
}

// True once `raw` holds a whole response: the server closed the connection,
// or the final response's Content-Length / last chunk has arrived.
bool ResponseComplete(std::string_view raw) {
  HttpResponse response;
  return ParseHttpResponse(raw, response);
}

}  // namespace

bool ParseHttpUrl(std::string_view url, HttpTarget& target) {
  // libcurl takes a URL without a scheme as http ("127.0.0.1:8888/x"), and
  // servers' AssistAddr settings rely on that.
  const std::size_t scheme = url.find("://");
  const std::string_view name = scheme == std::string_view::npos ? std::string_view("http") : url.substr(0, scheme);
  std::string_view rest = scheme == std::string_view::npos ? url : url.substr(scheme + 3);
  std::uint16_t port;
  if (EqualsIgnoreCase(name, "http")) {
    port = 80;
  } else if (EqualsIgnoreCase(name, "https")) {
    port = 443;
  } else {
    return false;
  }
  const std::size_t slash = rest.find_first_of("/?#");
  std::string_view authority = rest.substr(0, slash);
  std::string path = slash == std::string_view::npos ? "/" : std::string(rest.substr(slash));
  // Drop a fragment, and "user@" in front of the host.
  const std::size_t fragment = path.find('#');
  if (fragment != std::string::npos) {
    path.erase(fragment);
  }
  if (path.empty() || path.front() != '/') {
    path.insert(path.begin(), '/');
  }
  const std::size_t at = authority.rfind('@');
  if (at != std::string_view::npos) {
    authority.remove_prefix(at + 1);
  }
  std::string host;
  if (!ParseAuthority(authority, host, port)) {
    return false;
  }
  target.host = std::move(host);
  target.port = port;
  target.path = std::move(path);
  return true;
}

HttpTarget WebServer() {
  HttpTarget server;
  server.port = kDefaultWebPort;
  const char* value = std::getenv("RODECOMP_WEB_SERVER");
  if (value != nullptr && value[0] != '\0') {
    std::string_view text = value;
    // Accept a URL as well as "host[:port]"; only the address is used.
    const std::size_t scheme = text.find("://");
    if (scheme != std::string_view::npos) {
      text.remove_prefix(scheme + 3);
    }
    text = text.substr(0, text.find('/'));
    std::uint16_t port = kDefaultWebPort;
    std::string host;
    if (ParseAuthority(text, host, port)) {
      server.host = host;
      server.port = port;
      return server;
    }
    PORT_LOG_WARN("Web: RODECOMP_WEB_SERVER '%s' is not HOST[:PORT]; using the game server", value);
  }
  server.host = ConfiguredServerHost();
  return server;
}

bool ResolveWebTarget(std::string_view url, HttpTarget& target) {
  HttpTarget requested;
  if (!ParseHttpUrl(url, requested)) {
    return false;
  }
  target = WebServer();
  target.path = requested.path;
  const std::string from = HostHeader(requested);
  const std::string to = HostHeader(target);
  // Leaked: requests may still run while the client's globals are destroyed.
  static std::mutex& mutex = *new std::mutex;
  static std::set<std::string>& reported = *new std::set<std::string>;
  std::lock_guard lock(mutex);
  if (reported.insert(from).second) {
    PORT_LOG_INFO("Web: requests for %s go to %s (the port only talks to the configured web server; --web-server sets it)", from.c_str(),
                  to.c_str());
  }
  return true;
}

std::string BuildMultipartBody(const std::vector<FormPart>& parts, const std::string& boundary) {
  std::string body;
  for (const FormPart& part : parts) {
    body += "--" + boundary + "\r\n";
    body += "Content-Disposition: form-data; name=\"" + part.name + "\"";
    if (part.isFile) {
      body += "; filename=\"" + part.fileName + "\"";
    }
    body += "\r\n";
    if (!part.contentType.empty()) {
      body += "Content-Type: " + part.contentType + "\r\n";
    }
    body += "\r\n";
    body += part.value;
    body += "\r\n";
  }
  body += "--" + boundary + "--\r\n";
  return body;
}

bool ParseHttpResponse(std::string_view raw, HttpResponse& response) {
  for (;;) {
    const std::size_t headerEnd = raw.find("\r\n\r\n");
    if (headerEnd == std::string_view::npos) {
      return false;
    }
    const std::string_view head = raw.substr(0, headerEnd);
    std::string_view body = raw.substr(headerEnd + 4);

    // "HTTP/1.1 200 OK"
    const std::size_t lineEnd = head.find("\r\n");
    const std::string_view statusLine = head.substr(0, lineEnd);
    if (statusLine.size() < 12 || statusLine.compare(0, 5, "HTTP/") != 0) {
      return false;
    }
    const std::size_t space = statusLine.find(' ');
    if (space == std::string_view::npos || space + 4 > statusLine.size()) {
      return false;
    }
    long status = 0;
    for (std::size_t i = space + 1; i < space + 4; ++i) {
      if (statusLine[i] < '0' || statusLine[i] > '9') {
        return false;
      }
      status = status * 10 + (statusLine[i] - '0');
    }

    bool chunked = false;
    bool hasLength = false;
    std::size_t length = 0;
    std::string_view headers = lineEnd == std::string_view::npos ? std::string_view() : head.substr(lineEnd + 2);
    while (!headers.empty()) {
      const std::size_t end = headers.find("\r\n");
      const std::string_view line = headers.substr(0, end);
      headers = end == std::string_view::npos ? std::string_view() : headers.substr(end + 2);
      const std::size_t colon = line.find(':');
      if (colon == std::string_view::npos) {
        continue;
      }
      const std::string_view name = Trim(line.substr(0, colon));
      const std::string_view value = Trim(line.substr(colon + 1));
      if (EqualsIgnoreCase(name, "Transfer-Encoding")) {
        chunked = value.size() >= 7 && EqualsIgnoreCase(value.substr(value.size() - 7), "chunked");
      } else if (EqualsIgnoreCase(name, "Content-Length")) {
        const std::string text(value);
        char* parsedEnd = nullptr;
        const unsigned long long parsed = std::strtoull(text.c_str(), &parsedEnd, 10);
        if (text.empty() || parsedEnd == nullptr || *parsedEnd != '\0') {
          return false;
        }
        hasLength = true;
        length = static_cast<std::size_t>(parsed);
      }
    }

    // An interim response ("100 Continue") precedes the real one.
    if (status >= 100 && status < 200) {
      raw = body;
      continue;
    }

    response.status = status;
    if (chunked) {
      std::string decoded;
      for (;;) {
        const std::size_t sizeEnd = body.find("\r\n");
        if (sizeEnd == std::string_view::npos) {
          return false;
        }
        const std::string sizeText(body.substr(0, body.find_first_of(";\r")));
        char* parsedEnd = nullptr;
        const unsigned long long size = std::strtoull(sizeText.c_str(), &parsedEnd, 16);
        if (sizeText.empty() || parsedEnd == sizeText.c_str()) {
          return false;
        }
        body.remove_prefix(sizeEnd + 2);
        if (size == 0) {
          // Trailers (normally none) end with an empty line.
          if (body.find("\r\n") == std::string_view::npos) {
            return false;
          }
          break;
        }
        if (body.size() < size + 2) {
          return false;
        }
        decoded.append(body.data(), static_cast<std::size_t>(size));
        body.remove_prefix(static_cast<std::size_t>(size) + 2);
      }
      response.body = std::move(decoded);
      return true;
    }
    if (hasLength) {
      if (body.size() < length) {
        return false;
      }
      response.body.assign(body.data(), length);
      return true;
    }
    if (status == 204 || status == 304) {
      response.body.clear();
      return true;
    }
    // No length: the body runs to the end of the connection. The caller only
    // parses such a response once the server has closed it.
    return false;
  }
}

HttpError PostForm(const HttpTarget& target, const std::vector<FormPart>& parts, const std::vector<std::string>& extraHeaders,
                   int connectTimeoutMs, int totalTimeoutMs, HttpResponse& response) {
  EnsureWinsock();
  const auto start = std::chrono::steady_clock::now();
  const bool limited = totalTimeoutMs > 0;
  const auto deadline = start + std::chrono::milliseconds(totalTimeoutMs);
  int connectLimit = connectTimeoutMs;
  if (limited && (connectLimit <= 0 || connectLimit > totalTimeoutMs)) {
    connectLimit = totalTimeoutMs;
  }

  // A boundary that cannot occur in the parts (curl uses random ones too).
  std::string boundary;
  for (unsigned attempt = 0;; ++attempt) {
    boundary = "------------------------caravan" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
               std::to_string(attempt);
    const bool clash = std::any_of(parts.begin(), parts.end(), [&](const FormPart& part) { return part.value.find(boundary) != std::string::npos; });
    if (!clash) {
      break;
    }
  }
  const std::string body = BuildMultipartBody(parts, boundary);

  std::string request = "POST " + target.path + " HTTP/1.1\r\n";
  request += "Host: " + HostHeader(target) + "\r\n";
  request += "User-Agent: caravan\r\n";
  request += "Accept: */*\r\n";
  for (const std::string& header : extraHeaders) {
    request += header + "\r\n";
  }
  request += "Content-Type: multipart/form-data; boundary=" + boundary + "\r\n";
  request += "Content-Length: " + std::to_string(body.size()) + "\r\n";
  request += "Connection: close\r\n\r\n";
  request += body;

  Socket socket = kNoSocket;
  HttpError error = Connect(target, connectLimit, socket);
  if (error != HttpError::None) {
    return error;
  }
  error = SendAll(socket, request, deadline, limited);
  std::string raw;
  bool closed = false;
  while (error == HttpError::None) {
    bool timedOut = false;
    if (!WaitFor(socket, false, RemainingMs(deadline, limited), timedOut)) {
      error = timedOut ? HttpError::Timeout : HttpError::Receive;
      break;
    }
    char buffer[16 * 1024];
    const auto received = ::recv(socket, buffer, sizeof(buffer), 0);
    if (received < 0) {
      error = HttpError::Receive;
      break;
    }
    if (received == 0) {
      closed = true;
      break;
    }
    raw.append(buffer, static_cast<std::size_t>(received));
    if (ResponseComplete(raw)) {
      break;
    }
  }
  CloseSocket(socket);
  if (error != HttpError::None) {
    return error;
  }

  if (ParseHttpResponse(raw, response)) {
    return HttpError::None;
  }
  // A response without a length ends with the connection.
  const std::size_t headerEnd = raw.find("\r\n\r\n");
  if (closed && headerEnd != std::string::npos && raw.compare(0, 5, "HTTP/") == 0) {
    std::string withLength = raw.substr(0, headerEnd) + "\r\nContent-Length: " + std::to_string(raw.size() - headerEnd - 4) + raw.substr(headerEnd);
    if (ParseHttpResponse(withLength, response)) {
      return HttpError::None;
    }
  }
  return HttpError::BadResponse;
}

}  // namespace port::net
