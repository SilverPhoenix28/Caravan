// Entry point of the portable client (`ragexe`).
//
// The decompiled client starts in WinMain (Source/Client/Application/
// Launcher.cpp), which reads the command line the official patcher passes,
// loads the data folder from the current directory, creates the window and
// runs the mode loop. This main() only prepares that environment and calls it.
//
// Usage: ragexe [port options] [client arguments]
//   --data DIR     the Ragnarok data folder (data.grf, data/, System/, ...);
//                  default: RODECOMP_DATA_DIR, else the current directory
//   --frames N     close the window after N presented frames (smoke tests);
//                  message boxes are logged, not shown (RODECOMP_NO_DIALOGS=1)
//   --server HOST  the private server the official server names resolve to
//                  (RODECOMP_SERVER; default 127.0.0.1, see net/ServerRedirect.h)
//   --help         this text
// Everything else is passed to the client's command line. The port always adds
// "1rag1", the switch the official patcher passes to start the client.
//
// Environment: RODECOMP_LOG=debug for verbose logs.
// Exit code: whatever WinMain returns (0 normal exit), 3 for a bad command line.
// On Linux, <windows.h> is the port's stand-in (Port/compat/linux), which
// declares WinMain like the SDK does on Windows.
#if defined(_WIN32) && !defined(NOMINMAX)
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "app/DataFolder.h"
#include "platform/Log.h"

namespace {

void SetEnvironment(const char* name, const std::string& value) {
#if defined(_WIN32)
  _putenv_s(name, value.c_str());
#else
  setenv(name, value.c_str(), 1);
#endif
}

void PrintUsage() {
  std::fputs(
      "usage: ragexe [--data DIR] [--server HOST] [--frames N] [client arguments...]\n"
      "  --data DIR     Ragnarok data folder (default: $RODECOMP_DATA_DIR or the current directory)\n"
      "  --server HOST  private server (default: $RODECOMP_SERVER or 127.0.0.1); the official\n"
      "                 server names resolve to it, the port never contacts official servers\n"
      "  --frames N     close the window after N presented frames\n",
      stderr);
}

}  // namespace

int main(int argc, char** argv) {
  // "1rag1" is what the official patcher passes; WinMain refuses to start
  // without one of its known switches.
  std::string commandLine = "1rag1";
  for (int index = 1; index < argc; ++index) {
    const std::string_view argument = argv[index];
    const bool hasValue = index + 1 < argc;
    if (argument == "--data" && hasValue) {
      ++index;  // applied by DataFolder.cpp before main()
    } else if (argument == "--frames" && hasValue) {
      SetEnvironment("RODECOMP_EXIT_AFTER_FRAMES", argv[++index]);
      // Unattended run: log message boxes instead of waiting for a click.
      SetEnvironment("RODECOMP_NO_DIALOGS", "1");
    } else if (argument == "--server" && hasValue) {
      SetEnvironment("RODECOMP_SERVER", argv[++index]);
    } else if (argument == "--help" || argument == "-h") {
      PrintUsage();
      return 0;
    } else if (argument == "--data" || argument == "--frames" || argument == "--server") {
      PrintUsage();
      return 3;
    } else {
      commandLine += ' ';
      commandLine += argument;
    }
  }

  // The switch itself happened before the client's global constructors
  // (DataFolder.cpp); only report the outcome here.
  std::string failedFolder;
  std::string failure;
  if (port::app::DataFolderFailed(failedFolder, failure)) {
    PORT_LOG_ERROR("Cannot use data folder '%s': %s", failedFolder.c_str(), failure.c_str());
    return 3;
  }
  PORT_LOG_INFO("Data folder: %s", std::filesystem::current_path().string().c_str());

  // WinMain keeps the pointer (g_commandLine) and writes into it while parsing.
  std::vector<char> buffer(commandLine.begin(), commandLine.end());
  buffer.resize(buffer.size() + 1024, '\0');

#if defined(_WIN32)
  HINSTANCE instance = GetModuleHandleA(nullptr);
#else
  HINSTANCE instance = nullptr;
#endif
  const int result = WinMain(instance, nullptr, buffer.data(), SW_SHOWNORMAL);
  PORT_LOG_INFO("Client exited with %d", result);
  return result;
}
