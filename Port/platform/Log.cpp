#include "platform/Log.h"
#include "platform/NoDestroy.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace port {
namespace {

LogLevel InitialLevel() {
  const char* value = std::getenv("RODECOMP_LOG");
  if (value != nullptr && std::strcmp(value, "debug") == 0) {
    return LogLevel::Debug;
  }
  return LogLevel::Info;
}

std::atomic<LogLevel> g_minimumLevel{InitialLevel()};
PORT_NO_DESTROY std::mutex g_outputMutex;

const char* LevelTag(LogLevel level) {
  switch (level) {
  case LogLevel::Debug:
    return "debug";
  case LogLevel::Info:
    return "info";
  case LogLevel::Warn:
    return "warn";
  case LogLevel::Error:
    return "error";
  }
  return "?";
}

}  // namespace

void SetLogLevel(LogLevel level) {
  g_minimumLevel.store(level);
}

void Log(LogLevel level, const char* format, ...) {
  if (level < g_minimumLevel.load()) {
    return;
  }

  char message[2048];
  va_list args;
  va_start(args, format);
  std::vsnprintf(message, sizeof(message), format, args);
  va_end(args);

  std::lock_guard lock(g_outputMutex);
  std::fprintf(stderr, "[port:%s] %s\n", LevelTag(level), message);
  std::fflush(stderr);
#if defined(_WIN32)
  OutputDebugStringA("[port] ");
  OutputDebugStringA(message);
  OutputDebugStringA("\n");
#endif
}

void LogTodo(const char* name, const char* file, int line) {
  Log(LogLevel::Warn, "TODO: %s is not implemented yet (%s:%d)", name, file, line);
}

}  // namespace port

// Debugging aid for heap corruption (see Log.h).
extern "C" void rodecomp_port_heap_check(const char* where, const char* detail) {
#if defined(_WIN32)
  static const bool enabled = [] {
    const char* value = std::getenv("RODECOMP_HEAP_CHECK");
    return value != nullptr && value[0] == '1';
  }();
  if (!enabled) {
    return;
  }
  static bool reported = false;
  if (!reported && !HeapValidate(GetProcessHeap(), 0, nullptr)) {
    reported = true;
    port::Log(port::LogLevel::Error, "HEAP CORRUPT before %s (%s)", where, detail != nullptr ? detail : "");
  }
#else
  (void)where;
  (void)detail;
#endif
}
