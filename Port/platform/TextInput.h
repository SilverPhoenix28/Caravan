// The code page of the client's typed and pasted text (Linux and macOS).
//
// The host hands typed text and the clipboard to the shims as UTF-8; the
// client wants bytes in the code page it keeps its text in, which depends on
// the service, not on the process's ANSI code page: Brazil, Russia, Vietnam
// and others set g_textCodePage (1252, 1251, 1258, ...) while the port's ANSI
// code page stays 949 for the Korean file names. Converting to 949 turned
// every accented letter (é, ç, ã) into '?'. On Windows the input language's
// code page does this, so nothing is needed there.
#pragma once

namespace port {

// Sets the code page WM_CHAR and CF_TEXT use (CP_ACP, the default, means the
// ANSI code page). Called once the client has chosen its service
// (features/Features.cpp, after InitializeServiceStrings). Implemented by the
// Win32 shims (compat/linux/impl/User32.cpp); not available on Windows.
void SetClientTextCodePage(unsigned codePage);

}  // namespace port
