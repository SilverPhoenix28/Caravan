// Linux replacement for <windows.h>, limited to what the port's Source units
// use. Not a general Win32 emulation layer: see docs/NOTES.md ("Win32 surface").
//
// This directory is on the include path only for non-Windows builds; Windows
// builds see the real SDK header. A few units write <Windows.h>; CMake
// generates that spelling into the build tree (Port/client/CMakeLists.txt),
// because a second file differing only in case cannot live in a repository
// that is also checked out on Windows.
#pragma once

#include "win32/Win32Types.h"
#include "win32/Win32Constants.h"
#include "win32/Win32Api.h"

// The real <windows.h> also pulls in the IME API.
#include "imm.h"
