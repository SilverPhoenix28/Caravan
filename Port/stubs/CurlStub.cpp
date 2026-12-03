// Stand-in for libcurl.dll, backed by the port's HTTP client.
//
// The client loads libcurl at run time (Source/Network/Http/CURLMgr.cpp:
// LoadLibraryA("libcurl.dll") + GetProcAddress) and refuses to start when it
// is missing. The port answers that LoadLibraryA with its own executable (see
// compat/windows/ModuleImports.cpp; on Linux the Win32 shims do the same), and
// these exported functions are what GetProcAddress then finds.
//
// The client only posts multipart forms to its web services
// (Source/Network/Http/CURLPostHander.cpp): guild emblems, account and
// character settings, the party agency, the store backup. This file
// implements exactly the part of the libcurl API that code uses and hands the
// request to net/HttpClient, which sends it to the configured web server
// (rAthena's web-server) and never to the host the URL names (see
// HttpClient.h). Option and error numbers are libcurl's (curl/curl.h).
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <windows.h>

#include "net/HttpClient.h"
#include "platform/Log.h"

#if defined(_WIN32)
#define PORT_EXPORT __declspec(dllexport)
#else
#define PORT_EXPORT __attribute__((visibility("default")))
#endif

struct curl_slist;
struct curl_httppost;

namespace {

// CURLcode values the client can see.
constexpr int kCurlOk = 0;
constexpr int kCurlUrlMalformat = 3;
constexpr int kCurlCouldntResolveHost = 6;
constexpr int kCurlCouldntConnect = 7;
constexpr int kCurlWriteError = 23;
constexpr int kCurlReadError = 26;
constexpr int kCurlOperationTimedOut = 28;
constexpr int kCurlBadFunctionArgument = 43;
constexpr int kCurlSendError = 55;
constexpr int kCurlRecvError = 56;

// CURLformoption values.
constexpr int kFormCopyName = 1;
constexpr int kFormPtrName = 2;
constexpr int kFormCopyContents = 4;
constexpr int kFormPtrContents = 5;
constexpr int kFormContentsLength = 6;
constexpr int kFormFile = 10;
constexpr int kFormContentType = 14;
constexpr int kFormFileName = 16;
constexpr int kFormEnd = 17;
constexpr int kFormAddOk = 0;
constexpr int kFormAddUnknownOption = 6;
constexpr int kFormAddIncomplete = 7;

// CURLoption values. The type of the variadic argument follows from the
// number: below 10000 a long, then an object pointer, from 20000 a function
// pointer, from 30000 a curl_off_t.
constexpr int kOptWriteData = 10001;
constexpr int kOptUrl = 10002;
constexpr int kOptTimeout = 13;
constexpr int kOptHttpHeader = 10023;
constexpr int kOptHttpPost = 10024;
constexpr int kOptWriteFunction = 20011;
constexpr int kOptConnectTimeout = 78;
constexpr int kOptTimeoutMs = 155;
constexpr int kOptConnectTimeoutMs = 156;

constexpr int kInfoResponseCode = 0x200002;  // CURLINFO_LONG + 2

using WriteCallback = std::size_t (*)(char*, std::size_t, std::size_t, void*);

struct Form {
  std::vector<port::net::FormPart> parts;
  std::vector<std::string> files;  // per part: the path of a file part, else empty
};

struct Easy {
  std::string url;
  const curl_slist* headers = nullptr;
  const Form* form = nullptr;
  WriteCallback write = nullptr;
  void* writeData = nullptr;
  long timeoutMs = 0;
  long connectTimeoutMs = 0;
  long responseCode = 0;
};

// The file the client names for an upload (the guild emblem): a UTF-8 path
// (EmblemDataUploadAsyncWork converts it), Windows style.
bool ReadClientFile(const std::string& utf8Path, std::string& contents) {
  // To the ANSI code page, the encoding the client's own file calls use;
  // on Linux and macOS std::fopen then goes through the path translation
  // (compat/linux/impl/HostPathInterpose.c). Windows opens the wide name.
  const int wideLength = MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(), -1, nullptr, 0);
  if (wideLength <= 0) {
    return false;
  }
  std::wstring wide(static_cast<std::size_t>(wideLength), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, utf8Path.c_str(), -1, wide.data(), wideLength);
#if defined(_WIN32)
  std::FILE* file = _wfopen(wide.c_str(), L"rb");
#else
  const int ansiLength = WideCharToMultiByte(CP_ACP, 0, wide.c_str(), -1, nullptr, 0, nullptr, nullptr);
  if (ansiLength <= 0) {
    return false;
  }
  std::string ansi(static_cast<std::size_t>(ansiLength), '\0');
  WideCharToMultiByte(CP_ACP, 0, wide.c_str(), -1, ansi.data(), ansiLength, nullptr, nullptr);
  std::FILE* file = std::fopen(ansi.c_str(), "rb");
#endif
  if (file == nullptr) {
    return false;
  }
  contents.clear();
  char buffer[16 * 1024];
  std::size_t read;
  while ((read = std::fread(buffer, 1, sizeof(buffer), file)) > 0) {
    contents.append(buffer, read);
  }
  const bool failed = std::ferror(file) != 0;
  std::fclose(file);
  return !failed;
}

std::string BaseName(const std::string& path) {
  const std::size_t separator = path.find_last_of("\\/");
  return separator == std::string::npos ? path : path.substr(separator + 1);
}

// What curl sends for a file part: a type from a few known extensions.
std::string FileContentType(const std::string& name) {
  const std::size_t dot = name.rfind('.');
  std::string extension = dot == std::string::npos ? std::string() : name.substr(dot + 1);
  for (char& c : extension) {
    c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
  }
  if (extension == "gif") {
    return "image/gif";
  }
  if (extension == "jpg" || extension == "jpeg") {
    return "image/jpeg";
  }
  if (extension == "png") {
    return "image/png";
  }
  if (extension == "txt") {
    return "text/plain";
  }
  return "application/octet-stream";
}

int ToCurlCode(port::net::HttpError error) {
  switch (error) {
    case port::net::HttpError::None:
      return kCurlOk;
    case port::net::HttpError::Resolve:
      return kCurlCouldntResolveHost;
    case port::net::HttpError::Connect:
      return kCurlCouldntConnect;
    case port::net::HttpError::Send:
      return kCurlSendError;
    case port::net::HttpError::Timeout:
      return kCurlOperationTimedOut;
    case port::net::HttpError::Receive:
    case port::net::HttpError::BadResponse:
      return kCurlRecvError;
  }
  return kCurlRecvError;
}

const char* ErrorName(port::net::HttpError error) {
  switch (error) {
    case port::net::HttpError::None:
      return "ok";
    case port::net::HttpError::Resolve:
      return "cannot resolve the host";
    case port::net::HttpError::Connect:
      return "connection refused";
    case port::net::HttpError::Send:
      return "send failed";
    case port::net::HttpError::Receive:
      return "receive failed";
    case port::net::HttpError::Timeout:
      return "timed out";
    case port::net::HttpError::BadResponse:
      return "malformed response";
  }
  return "?";
}

}  // namespace

// libcurl's list type; the client only passes it back to curl.
struct curl_slist {
  char* data;
  curl_slist* next;
};

// The client sees only pointers to it.
struct curl_httppost {
  Form form;
};

extern "C" {

PORT_EXPORT int curl_global_init(long) {
  return kCurlOk;
}

PORT_EXPORT void curl_global_cleanup() {}

PORT_EXPORT curl_slist* curl_slist_append(curl_slist* list, const char* text) {
  if (text == nullptr) {
    return list;
  }
  auto* item = new curl_slist{new char[std::strlen(text) + 1], nullptr};
  std::strcpy(item->data, text);
  if (list == nullptr) {
    return item;
  }
  curl_slist* last = list;
  while (last->next != nullptr) {
    last = last->next;
  }
  last->next = item;
  return list;
}

PORT_EXPORT void curl_slist_free_all(curl_slist* list) {
  while (list != nullptr) {
    curl_slist* next = list->next;
    delete[] list->data;
    delete list;
    list = next;
  }
}

// curl_formadd(&first, &last, CURLFORM_COPYNAME, name, CURLFORM_COPYCONTENTS,
// value, CURLFORM_END) and the CURLFORM_FILE variant. Both pointers end up at
// the one form object.
PORT_EXPORT int curl_formadd(curl_httppost** first, curl_httppost** last, ...) {
  if (first == nullptr) {
    return kFormAddIncomplete;
  }
  port::net::FormPart part;
  std::string filePath;
  bool hasName = false;
  bool hasLength = false;
  long contentsLength = 0;
  const char* contents = nullptr;

  std::va_list arguments;
  va_start(arguments, last);
  int result = kFormAddOk;
  for (;;) {
    const int option = va_arg(arguments, int);
    if (option == kFormEnd) {
      break;
    }
    switch (option) {
      case kFormCopyName:
      case kFormPtrName:
        part.name = va_arg(arguments, const char*);
        hasName = true;
        break;
      case kFormCopyContents:
      case kFormPtrContents:
        contents = va_arg(arguments, const char*);
        break;
      case kFormContentsLength:
        contentsLength = va_arg(arguments, long);
        hasLength = true;
        break;
      case kFormFile:
        filePath = va_arg(arguments, const char*);
        part.isFile = true;
        break;
      case kFormContentType:
        part.contentType = va_arg(arguments, const char*);
        break;
      case kFormFileName:
        part.fileName = va_arg(arguments, const char*);
        break;
      default:
        PORT_LOG_WARN("libcurl: curl_formadd option %d not supported", option);
        result = kFormAddUnknownOption;
        break;
    }
    if (result != kFormAddOk) {
      break;
    }
  }
  va_end(arguments);
  if (result != kFormAddOk) {
    return result;
  }
  if (!hasName || (!part.isFile && contents == nullptr)) {
    return kFormAddIncomplete;
  }
  if (part.isFile) {
    if (part.fileName.empty()) {
      part.fileName = BaseName(filePath);
    }
    if (part.contentType.empty()) {
      part.contentType = FileContentType(part.fileName);
    }
  } else {
    part.value = hasLength ? std::string(contents, static_cast<std::size_t>(contentsLength)) : std::string(contents);
  }

  if (*first == nullptr) {
    *first = new curl_httppost;
  }
  (*first)->form.parts.push_back(std::move(part));
  (*first)->form.files.push_back(filePath);
  if (last != nullptr) {
    *last = *first;
  }
  return kFormAddOk;
}

PORT_EXPORT void curl_formfree(curl_httppost* form) {
  delete form;
}

PORT_EXPORT void* curl_easy_init() {
  return new Easy;
}

PORT_EXPORT int curl_easy_setopt(void* handle, int option, ...) {
  auto* easy = static_cast<Easy*>(handle);
  if (easy == nullptr) {
    return kCurlBadFunctionArgument;
  }
  std::va_list arguments;
  va_start(arguments, option);
  if (option < 10000) {
    const long value = va_arg(arguments, long);
    switch (option) {
      case kOptTimeout:
        easy->timeoutMs = value * 1000;
        break;
      case kOptConnectTimeout:
        easy->connectTimeoutMs = value * 1000;
        break;
      case kOptTimeoutMs:
        easy->timeoutMs = value;
        break;
      case kOptConnectTimeoutMs:
        easy->connectTimeoutMs = value;
        break;
      default:  // CURLOPT_POST and the like: the request is always a POST
        break;
    }
  } else if (option < 20000) {
    void* value = va_arg(arguments, void*);
    switch (option) {
      case kOptUrl:
        easy->url = value != nullptr ? static_cast<const char*>(value) : "";
        break;
      case kOptHttpHeader:
        easy->headers = static_cast<const curl_slist*>(value);
        break;
      case kOptHttpPost:
        easy->form = value != nullptr ? &static_cast<const curl_httppost*>(value)->form : nullptr;
        break;
      case kOptWriteData:
        easy->writeData = value;
        break;
      default:
        break;
    }
  } else if (option < 30000) {
    // Function pointers travel as such through "...".
    if (option == kOptWriteFunction) {
      easy->write = va_arg(arguments, WriteCallback);
    } else {
      (void)va_arg(arguments, WriteCallback);  // same size as any function pointer
    }
  } else {
    (void)va_arg(arguments, long long);
  }
  va_end(arguments);
  return kCurlOk;
}

PORT_EXPORT int curl_easy_perform(void* handle) {
  auto* easy = static_cast<Easy*>(handle);
  if (easy == nullptr) {
    return kCurlBadFunctionArgument;
  }
  easy->responseCode = 0;
  port::net::HttpTarget target;
  if (!port::net::ResolveWebTarget(easy->url, target)) {
    PORT_LOG_WARN("libcurl: not an HTTP URL: '%s'", easy->url.c_str());
    return kCurlUrlMalformat;
  }

  std::vector<port::net::FormPart> parts;
  if (easy->form != nullptr) {
    parts = easy->form->parts;
    for (std::size_t i = 0; i < parts.size(); ++i) {
      if (parts[i].isFile && !ReadClientFile(easy->form->files[i], parts[i].value)) {
        PORT_LOG_WARN("libcurl: cannot read '%s' for the form field %s", easy->form->files[i].c_str(), parts[i].name.c_str());
        return kCurlReadError;
      }
    }
  }

  // The client's headers, minus those that describe the transfer itself:
  // the HTTP client writes its own Content-Type (with the boundary), closes
  // the connection after the response and sends the body at once, without
  // waiting for "100 Continue".
  std::vector<std::string> headers;
  for (const curl_slist* item = easy->headers; item != nullptr; item = item->next) {
    const std::string header = item->data != nullptr ? item->data : "";
    const std::string name = header.substr(0, header.find(':'));
    bool skip = false;
    for (const char* own : {"content-type", "content-length", "expect", "connection", "host"}) {
      skip = skip || (name.size() == std::strlen(own) && _strnicmp(name.c_str(), own, name.size()) == 0);
    }
    if (!skip && !header.empty()) {
      headers.push_back(header);
    }
  }

  port::net::HttpResponse response;
  const port::net::HttpError error =
      port::net::PostForm(target, parts, headers, static_cast<int>(easy->connectTimeoutMs), static_cast<int>(easy->timeoutMs), response);
  if (error != port::net::HttpError::None) {
    PORT_LOG_WARN("libcurl: POST %s to %s:%u failed: %s", target.path.c_str(), target.host.c_str(), static_cast<unsigned>(target.port),
                  ErrorName(error));
    return ToCurlCode(error);
  }
  easy->responseCode = response.status;
  PORT_LOG_DEBUG("libcurl: POST %s -> %ld (%zu bytes)", target.path.c_str(), response.status, response.body.size());

  // Deliver the body in pieces, as libcurl does (at most CURL_MAX_WRITE_SIZE).
  if (easy->write != nullptr) {
    constexpr std::size_t kMaxWrite = 16 * 1024;
    for (std::size_t offset = 0; offset < response.body.size(); offset += kMaxWrite) {
      const std::size_t size = std::min(kMaxWrite, response.body.size() - offset);
      if (easy->write(response.body.data() + offset, 1, size, easy->writeData) != size) {
        return kCurlWriteError;
      }
    }
  }
  return kCurlOk;
}

PORT_EXPORT void curl_easy_cleanup(void* handle) {
  delete static_cast<Easy*>(handle);
}

PORT_EXPORT int curl_easy_getinfo(void* handle, int info, ...) {
  auto* easy = static_cast<Easy*>(handle);
  if (easy == nullptr) {
    return kCurlBadFunctionArgument;
  }
  std::va_list arguments;
  va_start(arguments, info);
  int result = kCurlBadFunctionArgument;
  if (info == kInfoResponseCode) {
    *va_arg(arguments, long*) = easy->responseCode;
    result = kCurlOk;
  }
  va_end(arguments);
  return result;
}

}  // extern "C"
