// Switches to the Ragnarok data folder before any client code runs.
//
// The original client is installed inside its data folder and relies on the
// current directory being that folder. Several managers load their scripts
// (System/*.lub) from global constructors, i.e. before main(), so changing the
// directory in main() is too late. This file's initializer runs ahead of the
// client's:
//   - MSVC: `#pragma init_seg(lib)` puts it before all user-level initializers;
//   - GCC / Clang: constructor priority 101 (the earliest available to programs);
//   - macOS: Mach-O ignores the priority, so this file is built into
//     libcaravan_launch.dylib, whose initializers run before the executable's.
//
// The folder comes from `--data DIR` on the command line (read from the OS
// here, since main's argv is not available yet), else RODECOMP_DATA_DIR, else
// the folder holding caravan.app (macOS) or the .AppImage (Linux).
// main() parses the same option again and only logs the result.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#elif defined(__APPLE__)
#include <crt_externs.h>
#endif

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "app/DataFolder.h"

namespace {

std::vector<std::string> ProcessArguments() {
  std::vector<std::string> arguments;
#if defined(_WIN32)
  int count = 0;
  wchar_t** wide = CommandLineToArgvW(GetCommandLineW(), &count);
  if (wide == nullptr) {
    return arguments;
  }
  for (int index = 0; index < count; ++index) {
    // Paths are passed on as UTF-8 through std::filesystem::u8path below.
    const int size = WideCharToMultiByte(CP_UTF8, 0, wide[index], -1, nullptr, 0, nullptr, nullptr);
    std::string text(size > 0 ? size - 1 : 0, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide[index], -1, text.data(), size, nullptr, nullptr);
    arguments.push_back(std::move(text));
  }
  LocalFree(wide);
#elif defined(__APPLE__)
  // No /proc on macOS; the C runtime keeps argv for the process.
  const int count = *_NSGetArgc();
  char** values = *_NSGetArgv();
  for (int index = 0; index < count; ++index) {
    arguments.emplace_back(values[index]);
  }
#else
  std::ifstream input("/proc/self/cmdline", std::ios::binary);
  std::string argument;
  while (std::getline(input, argument, '\0')) {
    arguments.push_back(argument);
  }
#endif
  return arguments;
}

std::string RequestedFolder() {
  const std::vector<std::string> arguments = ProcessArguments();
  for (std::size_t index = 1; index + 1 < arguments.size(); ++index) {
    if (arguments[index] == "--data") {
      return arguments[index + 1];
    }
  }
  const char* fromEnvironment = std::getenv("RODECOMP_DATA_DIR");
  if (fromEnvironment != nullptr) {
    return fromEnvironment;
  }
#if defined(__APPLE__)
  // caravan.app started from Finder has "/" as its directory. Like the Windows
  // client sits in its data folder, the app's default is the folder that
  // contains caravan.app (<folder>/caravan.app/Contents/MacOS/caravan).
  if (!arguments.empty()) {
    const std::filesystem::path executable = std::filesystem::path(arguments[0]);
    const std::filesystem::path bundle = executable.parent_path().parent_path().parent_path();
    if (bundle.extension() == ".app" && executable.parent_path().filename() == "MacOS") {
      std::error_code error;
      const std::filesystem::path absolute = std::filesystem::absolute(bundle, error);
      if (!error) {
        return absolute.parent_path().string();
      }
    }
  }
#elif defined(__linux__)
  // Started from an AppImage, the executable lives in a temporary mount and
  // the directory is wherever the file manager or shell was. The AppImage
  // runtime names the .AppImage file in APPIMAGE (an absolute path); like
  // caravan.app, the default is the folder that holds it.
  const char* appImage = std::getenv("APPIMAGE");
  if (appImage != nullptr && appImage[0] != '\0') {
    return std::filesystem::path(appImage).parent_path().string();
  }
#endif
  return std::string();
}

struct DataFolderInitializer {
  DataFolderInitializer() {
    const std::string folder = RequestedFolder();
    if (folder.empty()) {
      return;
    }
    std::error_code error;
#if defined(_WIN32)
    std::filesystem::current_path(std::filesystem::u8path(folder), error);
#else
    std::filesystem::current_path(folder, error);
#endif
    port::app::SetDataFolderResult(folder, error ? error.message() : std::string());
  }
};

std::string g_requested;
std::string g_error;
bool g_attempted = false;

}  // namespace

namespace port::app {

void SetDataFolderResult(const std::string& folder, const std::string& error) {
  g_attempted = true;
  g_requested = folder;
  g_error = error;
}

bool DataFolderFailed(std::string& folder, std::string& error) {
  folder = g_requested;
  error = g_error;
  return g_attempted && !g_error.empty();
}

}  // namespace port::app

#if defined(_MSC_VER)
#pragma warning(disable : 4073)  // "initializers put in library initialization area" is the point
#pragma init_seg(lib)
DataFolderInitializer g_dataFolderInitializer;
#else
__attribute__((init_priority(101))) DataFolderInitializer g_dataFolderInitializer;
#endif
