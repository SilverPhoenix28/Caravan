// Minimal logging for the port.
//
// Everything goes to stderr (and, on Windows, to the debugger output). Unfinished
// shims must call PORT_TODO("ApiName") instead of silently returning garbage: it
// logs once per call site, so a hot path does not flood the log.
#pragma once

namespace port {

enum class LogLevel { Debug, Info, Warn, Error };

#if defined(__GNUC__) || defined(__clang__)
[[gnu::format(printf, 2, 3)]]
#endif
void Log(LogLevel level, const char* format, ...);

// Reports an unimplemented shim. Called through PORT_TODO, once per call site.
void LogTodo(const char* name, const char* file, int line);

// Minimum level that is printed (default Info, or Debug when the environment
// variable RODECOMP_LOG=debug is set).
void SetLogLevel(LogLevel level);

}  // namespace port

#define PORT_LOG_DEBUG(...) ::port::Log(::port::LogLevel::Debug, __VA_ARGS__)
#define PORT_LOG_INFO(...) ::port::Log(::port::LogLevel::Info, __VA_ARGS__)
#define PORT_LOG_WARN(...) ::port::Log(::port::LogLevel::Warn, __VA_ARGS__)
#define PORT_LOG_ERROR(...) ::port::Log(::port::LogLevel::Error, __VA_ARGS__)

// A function-local static makes the report thread-safe and one-shot per site.
#define PORT_TODO(name)                                                         \
  do {                                                                          \
    static const bool port_todo_reported_ = (::port::LogTodo((name), __FILE__, __LINE__), true); \
    (void)port_todo_reported_;                                                  \
  } while (0)

// Heap corruption hunting: with RODECOMP_HEAP_CHECK=1 (Windows), validates the
// process heap and logs the first call site that finds it corrupt. Callable
// from C (e.g. the Lua copy in Port/thirdparty).
extern "C" void rodecomp_port_heap_check(const char* where, const char* detail);
