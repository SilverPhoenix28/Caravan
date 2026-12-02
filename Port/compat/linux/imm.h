// Linux replacement for <imm.h>. The port feeds IME composition from SDL3 text
// editing events (Port/platform, phase 7); these functions read that state.
#pragma once

#include "windows.h"

struct CANDIDATELIST {
  DWORD dwSize;
  DWORD dwStyle;
  DWORD dwCount;
  DWORD dwSelection;
  DWORD dwPageStart;
  DWORD dwPageSize;
  DWORD dwOffset[1];
};
typedef CANDIDATELIST* LPCANDIDATELIST;

extern "C" {
HIMC ImmGetContext(HWND window);
BOOL ImmReleaseContext(HWND window, HIMC context);
LONG ImmGetCompositionStringA(HIMC context, DWORD index, LPVOID buffer, DWORD size);
LONG ImmGetCompositionStringW(HIMC context, DWORD index, LPVOID buffer, DWORD size);
DWORD ImmGetCandidateListW(HIMC context, DWORD index, LPCANDIDATELIST list, DWORD size);
BOOL ImmGetConversionStatus(HIMC context, LPDWORD conversion, LPDWORD sentence);
BOOL ImmSetConversionStatus(HIMC context, DWORD conversion, DWORD sentence);
UINT ImmGetVirtualKey(HWND window);
BOOL ImmNotifyIME(HIMC context, DWORD action, DWORD index, DWORD value);
}
