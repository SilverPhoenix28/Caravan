// Linux stand-in for <tlhelp32.h>. Client/Application/Launcher.cpp resolves
// the snapshot functions with GetProcAddress (null in the port), so only the
// record type and flag are needed.
#pragma once

#include "windows.h"

#define TH32CS_SNAPPROCESS 0x00000002

struct PROCESSENTRY32 {
  DWORD dwSize;
  DWORD cntUsage;
  DWORD th32ProcessID;
  ULONG_PTR th32DefaultHeapID;
  DWORD th32ModuleID;
  DWORD cntThreads;
  DWORD th32ParentProcessID;
  LONG pcPriClassBase;
  DWORD dwFlags;
  CHAR szExeFile[MAX_PATH];
};
typedef PROCESSENTRY32* LPPROCESSENTRY32;

// Named by Security/ProcessSecurity.h (a declaration only: the unit is excluded).
struct MODULEENTRY32;
