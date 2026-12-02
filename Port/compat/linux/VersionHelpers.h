// Linux stand-in for <VersionHelpers.h>. Utility/AES.h asks for Windows 8+ to
// pick the CNG code path; the port's bcrypt implementation is always present.
#pragma once

#include "windows.h"

inline bool IsWindows8OrGreater() {
  return true;
}
inline bool IsWindowsVistaOrGreater() {
  return true;
}
inline bool IsWindows7OrGreater() {
  return true;
}
