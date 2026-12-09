// Windows: every message box the client shows is also written to the port log
// (the client reports most load errors that way). With RODECOMP_NO_DIALOGS=1
// (set by `caravan --frames N`) the box is not shown and the call returns as if
// the default button was pressed, so automated runs never block.
//
// Same technique as RegistryImports.cpp: the client calls MessageBoxA through
// its import pointer, which this file defines. Compiled into caravan directly.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdlib>

#include "platform/Log.h"
#include "platform/MessageBoxFilter.h"

namespace {

using MessageBoxFunction = int(WINAPI*)(HWND, LPCSTR, LPCSTR, UINT);

int DefaultButton(UINT type) {
  switch (type & MB_TYPEMASK) {
    case MB_OKCANCEL:
    case MB_YESNOCANCEL:
    case MB_RETRYCANCEL:
      return IDCANCEL;
    case MB_YESNO:
      return IDNO;
    case MB_ABORTRETRYIGNORE:
      return IDABORT;
    default:
      return IDOK;
  }
}

int WINAPI PortMessageBoxA(HWND window, LPCSTR text, LPCSTR caption, UINT type) {
  // Texts are CP949 like the rest of the client's strings.
  rodecomp_port_heap_check("MessageBoxA", caption);
  char directory[MAX_PATH] = {};
  GetCurrentDirectoryA(MAX_PATH, directory);
  PORT_LOG_WARN("MessageBox [%s]: %s", caption != nullptr ? caption : "", text != nullptr ? text : "");
  PORT_LOG_DEBUG("  (current directory: %s)", directory);
  const char* noDialogs = std::getenv("RODECOMP_NO_DIALOGS");
  // A filtered box (CARAVAN_IGNORE_ERRORS) is only logged, as above.
  if ((noDialogs != nullptr && noDialogs[0] == '1') || port::MessageBoxFiltered(text, caption)) {
    return DefaultButton(type);
  }
  static const auto real = reinterpret_cast<MessageBoxFunction>(
      reinterpret_cast<void*>(GetProcAddress(LoadLibraryA("user32.dll"), "MessageBoxA")));
  return real(window, text, caption, type);
}

}  // namespace

extern "C" {
MessageBoxFunction __imp_MessageBoxA = &PortMessageBoxA;
}
