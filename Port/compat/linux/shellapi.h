// Linux replacement for <shellapi.h>. ShellExecuteA opens URLs and files with
// SDL_OpenURL; SHFileOperationA (directory delete) uses std::filesystem.
#pragma once

#include "windows.h"

struct SHFILEOPSTRUCTA {
  HWND hwnd;
  UINT wFunc;
  LPCSTR pFrom;
  LPCSTR pTo;
  WORD fFlags;
  BOOL fAnyOperationsAborted;
  LPVOID hNameMappings;
  LPCSTR lpszProgressTitle;
};
typedef SHFILEOPSTRUCTA* LPSHFILEOPSTRUCTA;

extern "C" {
int SHFileOperationA(LPSHFILEOPSTRUCTA operation);
}
