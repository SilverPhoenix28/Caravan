// A filter the message box shims (compat/windows/DialogImports.cpp,
// compat/linux/impl/User32.cpp) consult after logging a box: when it answers
// true the box is not shown and the call returns its default button, as with
// RODECOMP_NO_DIALOGS=1. CARAVAN_IGNORE_ERRORS installs one at startup.
#pragma once

namespace port {

// `text` and `caption` are the client's CP949 strings (either may be null).
using MessageBoxFilter = bool (*)(const char* text, const char* caption);

void SetMessageBoxFilter(MessageBoxFilter filter);

// False when no filter is installed.
bool MessageBoxFiltered(const char* text, const char* caption);

}  // namespace port
