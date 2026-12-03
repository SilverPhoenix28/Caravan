// A small HTTP/1.1 client for the client's web services (rAthena's
// web-server: guild emblems, user / character settings, party agency, store
// backup).
//
// The client posts multipart forms through libcurl (Source/Network/Http/
// CURLPostHander.cpp); the port's libcurl stand-in (stubs/CurlStub.cpp)
// forwards those requests here. Only what the client needs is supported:
// POST of multipart/form-data over plain HTTP, Content-Length or chunked
// responses, one request per connection.
//
// Every request goes to the configured web server, whatever host the URL
// names: the client takes its web addresses from its Lua tables
// (CSession::ResolveAccountServiceBase), which point at the publisher's hosts
// and raw IP addresses, so a redirect by domain (net/ServerRedirect) would not
// be enough to keep the port away from official servers. Only the URL's path
// is kept. The web server is `--web-server HOST[:PORT]` (RODECOMP_WEB_SERVER),
// default the game server (`--server`) on port 8888, rAthena's default.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace port::net {

struct HttpTarget {
  std::string host;
  std::uint16_t port = 80;
  std::string path = "/";  // with the query, if any
};

// Splits "[http[s]://]host[:port][/path]" (IPv6 hosts in brackets). An https
// URL defaults to port 443. Returns false for anything else.
bool ParseHttpUrl(std::string_view url, HttpTarget& target);

// The configured web server ("host[:port]", default port 8888).
HttpTarget WebServer();

// Where a request for `url` really goes: the web server, with the URL's path.
// Logs once per original host. False when `url` is not an HTTP URL.
bool ResolveWebTarget(std::string_view url, HttpTarget& target);

struct FormPart {
  std::string name;
  std::string value;     // the field's text, or the file's contents
  std::string fileName;  // set for file parts (filename="...")
  std::string contentType;
  bool isFile = false;
};

// The multipart/form-data body for `parts`, delimited by `boundary`.
std::string BuildMultipartBody(const std::vector<FormPart>& parts, const std::string& boundary);

struct HttpResponse {
  long status = 0;
  std::string body;
};

// Parses a complete response (status line, headers, body). Skips interim 1xx
// responses; decodes chunked bodies. False when it is malformed or truncated.
bool ParseHttpResponse(std::string_view raw, HttpResponse& response);

enum class HttpError {
  None,
  Resolve,
  Connect,
  Send,
  Receive,
  Timeout,
  BadResponse,
};

// POSTs `parts` to `target` and waits for the whole response. Timeouts are in
// milliseconds (0: none); `totalTimeoutMs` covers the whole exchange.
// `extraHeaders` are sent as given ("Name: value").
HttpError PostForm(const HttpTarget& target, const std::vector<FormPart>& parts, const std::vector<std::string>& extraHeaders,
                   int connectTimeoutMs, int totalTimeoutMs, HttpResponse& response);

}  // namespace port::net
