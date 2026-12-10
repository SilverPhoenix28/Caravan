// Entry point of the portable client (`caravan`).
//
// The decompiled client starts in WinMain (Source/Client/Application/
// Launcher.cpp), which reads the command line the official patcher passes,
// loads the data folder from the current directory, creates the window and
// runs the mode loop. This main() only prepares that environment and calls it.
//
// Usage: caravan [port options] [client arguments]
//   --data DIR     the Ragnarok data folder (data.grf, data/, System/, ...);
//                  default: RODECOMP_DATA_DIR, else the current directory
//   --frames N     close the window after N presented frames (smoke tests);
//                  message boxes are logged, not shown (RODECOMP_NO_DIALOGS=1)
//   --server HOST  the private server the official server names resolve to
//                  (RODECOMP_SERVER; default 127.0.0.1, see net/ServerRedirect.h);
//                  not in a build with CARAVAN_CLIENTINFO, where clientinfo.xml
//                  alone names the server
//   --web-server HOST[:PORT]
//                  where the client's web requests go (guild emblems, saved
//                  settings; RODECOMP_WEB_SERVER; default the --server host on
//                  port 8888, rAthena's web-server; see net/HttpClient.h)
//   --help         this text
// Everything else is passed to the client's command line. The port always adds
// "1rag1", the switch the official patcher passes to start the client.
//
// Environment: RODECOMP_LOG=debug for verbose logs.
// Exit code: whatever WinMain returns (0 normal exit), 3 for a bad command line.
// On Linux, <windows.h> is the port's stand-in (Port/compat/linux), which
// declares WinMain like the SDK does on Windows.
//
// CARAVAN_NO_CONSOLE (Windows, Port/client/CMakeLists.txt) links this file
// into a GUI-subsystem executable, so no console window opens with the game.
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
#include "features/CaravanHooks.h"
#include "platform/Log.h"

namespace {

void SetEnvironment(const char* name, const std::string& value) {
#if defined(_WIN32)
  _putenv_s(name, value.c_str());
#else
  setenv(name, value.c_str(), 1);
#endif
}

#if defined(_WIN32) && defined(CARAVAN_NO_CONSOLE)
// A GUI-subsystem process gets no console: started from a terminal, its
// stdout and stderr (the port's log, --help) would go nowhere. Attach to the
// terminal's console and point the streams that have no handle at it. A
// stream the parent redirected (ctest, `caravan > log.txt`) keeps its file.
// The terminal does not wait for a GUI program, so its prompt comes back at
// once and the log lines appear after it.
void AttachParentConsole() {
  const auto missing = [](DWORD which) {
    const HANDLE handle = GetStdHandle(which);
    return handle == nullptr || handle == INVALID_HANDLE_VALUE;
  };
  const bool needOut = missing(STD_OUTPUT_HANDLE);
  const bool needErr = missing(STD_ERROR_HANDLE);
  if ((!needOut && !needErr) || !AttachConsole(ATTACH_PARENT_PROCESS)) {
    return;  // nothing to fix, or started from Explorer: no console at all
  }
  FILE* stream = nullptr;
  if (needOut) {
    freopen_s(&stream, "CONOUT$", "w", stdout);
  }
  if (needErr) {
    freopen_s(&stream, "CONOUT$", "w", stderr);
  }
}
#endif

void PrintUsage() {
  if (CaravanServerFromClientInfo()) {
    std::fputs(
        "usage: caravan [--data DIR] [--frames N] [--web-server HOST[:PORT]] [client arguments...]\n"
        "  --data DIR     Ragnarok data folder (default: $RODECOMP_DATA_DIR or the current directory)\n"
        "  --frames N     close the window after N presented frames\n"
        "  --web-server HOST[:PORT]  web services such as guild emblems (default: $RODECOMP_WEB_SERVER\n"
        "                 or the server's host on port 8888)\n"
        "The server is the one of data\\clientinfo.xml (this build reads it; --server is not used).\n",
        stderr);
    return;
  }
  std::fputs(
      "usage: caravan [--data DIR] [--server HOST] [--web-server HOST[:PORT]] [--frames N] [client arguments...]\n"
      "  --data DIR     Ragnarok data folder (default: $RODECOMP_DATA_DIR or the current directory)\n"
      "  --server HOST  private server (default: $RODECOMP_SERVER or 127.0.0.1); the official\n"
      "                 server names resolve to it, the port never contacts official servers\n"
      "  --web-server HOST[:PORT]  web services such as guild emblems (default: $RODECOMP_WEB_SERVER\n"
      "                 or the --server host on port 8888, rAthena's web-server)\n"
      "  --frames N     close the window after N presented frames\n",
      stderr);
}

}  // namespace

int main(int argc, char** argv) {
#if defined(_WIN32) && defined(CARAVAN_NO_CONSOLE)
  AttachParentConsole();
#endif
  // "1rag1" is what the official patcher passes; WinMain refuses to start
  // without one of its known switches.
  std::string commandLine = "1rag1";
  const bool serverFromClientInfo = CaravanServerFromClientInfo();
  if (serverFromClientInfo && std::getenv("RODECOMP_SERVER") != nullptr) {
    PORT_LOG_WARN("RODECOMP_SERVER ignored: this build takes the server from clientinfo.xml");
    SetEnvironment("RODECOMP_SERVER", "");
  }
  for (int index = 1; index < argc; ++index) {
    const std::string_view argument = argv[index];
    const bool hasValue = index + 1 < argc;
    if (argument == "--data" && hasValue) {
      ++index;  // applied by DataFolder.cpp before main()
    } else if (argument == "--frames" && hasValue) {
      SetEnvironment("RODECOMP_EXIT_AFTER_FRAMES", argv[++index]);
      // Unattended run: log message boxes instead of waiting for a click.
      SetEnvironment("RODECOMP_NO_DIALOGS", "1");
    } else if (argument == "--server" && hasValue && serverFromClientInfo) {
      PORT_LOG_WARN("--server %s ignored: this build takes the server from clientinfo.xml", argv[++index]);
    } else if (argument == "--server" && hasValue) {
      SetEnvironment("RODECOMP_SERVER", argv[++index]);
    } else if (argument == "--web-server" && hasValue) {
      SetEnvironment("RODECOMP_WEB_SERVER", argv[++index]);
    } else if (argument == "--help" || argument == "-h") {
      PrintUsage();
      return 0;
    } else if (argument == "--data" || argument == "--frames" || argument == "--server" || argument == "--web-server") {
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
