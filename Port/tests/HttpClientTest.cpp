// The HTTP client behind the libcurl stand-in (net/HttpClient): URL and
// response parsing, the multipart body, and a POST to a one-shot server on
// the loopback interface, sent through the web server redirection.
#include <atomic>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include "TestMain.h"
#include "net/HttpClient.h"

#if defined(_WIN32)
#if !defined(NOMINMAX)
#define NOMINMAX
#endif
#if !defined(WIN32_LEAN_AND_MEAN)
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using Socket = SOCKET;
void CloseSocket(Socket socket) { closesocket(socket); }
void SetEnvironment(const char* name, const char* value) { _putenv_s(name, value); }
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using Socket = int;
void CloseSocket(Socket socket) { close(socket); }
void SetEnvironment(const char* name, const char* value) { setenv(name, value, 1); }
#endif

using port::net::FormPart;
using port::net::HttpResponse;
using port::net::HttpTarget;

namespace {

void TestParseUrl() {
  HttpTarget target;
  PORT_CHECK(port::net::ParseHttpUrl("http://example.org/emblem/download", target));
  PORT_CHECK(target.host == "example.org" && target.port == 80 && target.path == "/emblem/download");
  PORT_CHECK(port::net::ParseHttpUrl("HTTPS://10.0.0.1:8443", target));
  PORT_CHECK(target.host == "10.0.0.1" && target.port == 8443 && target.path == "/");
  PORT_CHECK(port::net::ParseHttpUrl("https://host?x=1#frag", target));
  PORT_CHECK(target.port == 443 && target.path == "/?x=1");
  PORT_CHECK(port::net::ParseHttpUrl("http://[::1]:8888/a", target));
  PORT_CHECK(target.host == "::1" && target.port == 8888 && target.path == "/a");
  // No scheme: http, like libcurl (AssistAddr = "127.0.0.1:8888").
  PORT_CHECK(port::net::ParseHttpUrl("127.0.0.1:8888/emblem/upload", target));
  PORT_CHECK(target.host == "127.0.0.1" && target.port == 8888 && target.path == "/emblem/upload");
  PORT_CHECK(port::net::ParseHttpUrl("localhost/x", target));
  PORT_CHECK(target.host == "localhost" && target.port == 80 && target.path == "/x");
  PORT_CHECK(!port::net::ParseHttpUrl("", target));
  PORT_CHECK(!port::net::ParseHttpUrl("/path/only", target));
  PORT_CHECK(!port::net::ParseHttpUrl("ftp://host/", target));
  PORT_CHECK(!port::net::ParseHttpUrl("http://host:99999/", target));
  PORT_CHECK(!port::net::ParseHttpUrl("http:///path", target));
}

void TestWebServer() {
  SetEnvironment("RODECOMP_WEB_SERVER", "");
  SetEnvironment("RODECOMP_SERVER", "192.0.2.7");
  HttpTarget target;
  // Official hosts and raw addresses alike end up at the web server.
  PORT_CHECK(port::net::ResolveWebTarget("https://kro-assist.ragnarok.co.kr/emblem/upload", target));
  PORT_CHECK(target.host == "192.0.2.7" && target.port == 8888 && target.path == "/emblem/upload");
  PORT_CHECK(port::net::ResolveWebTarget("http://211.172.247.115:8080/userconfig/load", target));
  PORT_CHECK(target.host == "192.0.2.7" && target.port == 8888 && target.path == "/userconfig/load");
  SetEnvironment("RODECOMP_WEB_SERVER", "web.local:9000");
  PORT_CHECK(port::net::ResolveWebTarget("http://x/y", target));
  PORT_CHECK(target.host == "web.local" && target.port == 9000 && target.path == "/y");
  SetEnvironment("RODECOMP_WEB_SERVER", "http://web.local/ignored");
  PORT_CHECK(port::net::ResolveWebTarget("http://x/y", target));
  PORT_CHECK(target.host == "web.local" && target.port == 8888);
  PORT_CHECK(!port::net::ResolveWebTarget("", target));
}

void TestMultipart() {
  std::vector<FormPart> parts(2);
  parts[0].name = "AID";
  parts[0].value = "2000000";
  parts[1].name = "Img";
  parts[1].value = std::string("GIF\0x", 5);
  parts[1].fileName = "e.gif";
  parts[1].contentType = "image/gif";
  parts[1].isFile = true;
  const std::string body = port::net::BuildMultipartBody(parts, "B");
  const std::string expected = std::string(
                                   "--B\r\nContent-Disposition: form-data; name=\"AID\"\r\n\r\n2000000\r\n"
                                   "--B\r\nContent-Disposition: form-data; name=\"Img\"; filename=\"e.gif\"\r\nContent-Type: image/gif\r\n\r\n") +
                               std::string("GIF\0x", 5) + "\r\n--B--\r\n";
  PORT_CHECK(body == expected);
}

void TestParseResponse() {
  HttpResponse response;
  PORT_CHECK(port::net::ParseHttpResponse("HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\nabc", response));
  PORT_CHECK(response.status == 200 && response.body == "abc");
  PORT_CHECK(!port::net::ParseHttpResponse("HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nabc", response));
  PORT_CHECK(port::net::ParseHttpResponse("HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 404 Not Found\r\ncontent-length: 0\r\n\r\n", response));
  PORT_CHECK(response.status == 404 && response.body.empty());
  PORT_CHECK(port::net::ParseHttpResponse("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n2;x=y\r\nde\r\n0\r\n\r\n", response));
  PORT_CHECK(response.status == 200 && response.body == "abcde");
  PORT_CHECK(!port::net::ParseHttpResponse("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nab", response));
  PORT_CHECK(!port::net::ParseHttpResponse("HTTP/1.1 200 OK\r\n\r\nno length", response));
  PORT_CHECK(!port::net::ParseHttpResponse("garbage\r\n\r\n", response));
}

// Accepts one connection, keeps the request, answers with `reply`.
struct OneShotServer {
  Socket listener;
  std::uint16_t port = 0;
  std::string request;
  std::thread thread;

  bool Start(std::string reply) {
    listener = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 || ::listen(listener, 1) != 0) {
      return false;
    }
    socklen_t length = sizeof(address);
    getsockname(listener, reinterpret_cast<sockaddr*>(&address), &length);
    port = ntohs(address.sin_port);
    thread = std::thread([this, reply = std::move(reply)] {
      Socket client = ::accept(listener, nullptr, nullptr);
      // Read the head, then as much body as Content-Length announces.
      char buffer[4096];
      for (;;) {
        const auto received = ::recv(client, buffer, sizeof(buffer), 0);
        if (received <= 0) {
          break;
        }
        request.append(buffer, static_cast<std::size_t>(received));
        const std::size_t headEnd = request.find("\r\n\r\n");
        const std::size_t lengthAt = request.find("Content-Length: ");
        if (headEnd != std::string::npos && lengthAt != std::string::npos &&
            request.size() >= headEnd + 4 + std::stoul(request.substr(lengthAt + 16))) {
          break;
        }
      }
      ::send(client, reply.data(), static_cast<int>(reply.size()), 0);
      CloseSocket(client);
    });
    return true;
  }

  void Stop() {
    if (thread.joinable()) {
      thread.join();
    }
    CloseSocket(listener);
  }
};

void TestPost() {
#if defined(_WIN32)
  WSADATA data;
  WSAStartup(MAKEWORD(2, 2), &data);
#endif
  OneShotServer server;
  // No Content-Length: the body runs until the server closes.
  PORT_CHECK(server.Start("HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\n\r\nEMBLEM"));
  SetEnvironment("RODECOMP_WEB_SERVER", ("127.0.0.1:" + std::to_string(server.port)).c_str());

  HttpTarget target;
  PORT_CHECK(port::net::ResolveWebTarget("https://kro-assist.ragnarok.co.kr/emblem/download", target));
  std::vector<FormPart> parts(2);
  parts[0].name = "GDID";
  parts[0].value = "42";
  parts[1].name = "Version";
  parts[1].value = "3";
  HttpResponse response;
  const auto error = port::net::PostForm(target, parts, {"X-Test: 1"}, 3000, 5000, response);
  server.Stop();
  PORT_CHECK(error == port::net::HttpError::None);
  PORT_CHECK(response.status == 200 && response.body == "EMBLEM");
  PORT_CHECK(server.request.rfind("POST /emblem/download HTTP/1.1\r\n", 0) == 0);
  PORT_CHECK(server.request.find("\r\nHost: 127.0.0.1:" + std::to_string(server.port) + "\r\n") != std::string::npos);
  PORT_CHECK(server.request.find("\r\nX-Test: 1\r\n") != std::string::npos);
  PORT_CHECK(server.request.find("Content-Type: multipart/form-data; boundary=") != std::string::npos);
  PORT_CHECK(server.request.find("name=\"GDID\"\r\n\r\n42\r\n") != std::string::npos);
  PORT_CHECK(server.request.find("name=\"Version\"\r\n\r\n3\r\n") != std::string::npos);

  // Nobody listens there any more.
  const auto refused = port::net::PostForm(target, parts, {}, 1000, 2000, response);
  PORT_CHECK(refused == port::net::HttpError::Connect || refused == port::net::HttpError::Timeout);
}

}  // namespace

int main() {
  TestParseUrl();
  TestWebServer();
  TestMultipart();
  TestParseResponse();
  TestPost();
  return port::test::Finish();
}
