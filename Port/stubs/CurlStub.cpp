// Stand-in for libcurl.dll.
//
// The client loads libcurl at run time (Source/Network/Http/CURLMgr.cpp:
// LoadLibraryA("libcurl.dll") + GetProcAddress) and refuses to start when it
// is missing. It uses curl only for web forms posted to the publisher's
// services. The port answers that LoadLibraryA with its own executable (see
// compat/windows/ModuleImports.cpp; on Linux the Win32 shims do the same), and
// these exported functions are what GetProcAddress then finds:
// initialisation succeeds, but curl_easy_init returns null, so every request
// fails with CURLE_FAILED_INIT, which the client already handles.
#include <cstdarg>

#include "platform/Log.h"

#if defined(_WIN32)
#define PORT_EXPORT __declspec(dllexport)
#else
#define PORT_EXPORT __attribute__((visibility("default")))
#endif

struct curl_slist;
struct curl_httppost;

extern "C" {

PORT_EXPORT int curl_global_init(long) {
  PORT_LOG_INFO("libcurl: port stand-in (web requests are disabled)");
  return 0;
}

PORT_EXPORT void curl_global_cleanup() {}

PORT_EXPORT curl_slist* curl_slist_append(curl_slist* list, const char*) { return list; }

PORT_EXPORT void curl_slist_free_all(curl_slist*) {}

PORT_EXPORT int curl_formadd(curl_httppost**, curl_httppost**, ...) { return 0; }

PORT_EXPORT void curl_formfree(curl_httppost*) {}

PORT_EXPORT void* curl_easy_init() {
  PORT_TODO("libcurl (web requests)");
  return nullptr;
}

PORT_EXPORT int curl_easy_setopt(void*, int, ...) { return 2; }  // CURLE_FAILED_INIT

PORT_EXPORT int curl_easy_perform(void*) { return 2; }

PORT_EXPORT void curl_easy_cleanup(void*) {}

PORT_EXPORT int curl_easy_getinfo(void*, int, ...) { return 2; }

}  // extern "C"
