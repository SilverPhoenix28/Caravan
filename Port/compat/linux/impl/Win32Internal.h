// Shared helpers of the Linux Win32 shims (Port/compat/linux/impl/*.cpp).
//
// The shims implement the Win32 functions declared in ../win32/Win32Api.h and
// the other headers of Port/compat/linux on top of POSIX and SDL3. Nothing
// here is visible to Source/; only the shims include this header.
#pragma once

#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>

#include "windows.h"

struct SDL_Window;

// Win32 constants the shims need that Source/ does not use (so
// ../win32/Win32Constants.h does not define them).
#ifndef WAIT_FAILED
#define WAIT_FAILED ((DWORD)0xFFFFFFFF)
#endif
#ifndef WM_QUIT
#define WM_QUIT 0x0012
#endif
#ifndef WM_SYSKEYUP
#define WM_SYSKEYUP 0x0105
#endif
#ifndef WM_SYSCHAR
#define WM_SYSCHAR 0x0106
#endif
#ifndef WM_MBUTTONDOWN
#define WM_MBUTTONDOWN 0x0207
#define WM_MBUTTONUP 0x0208
#define WM_MBUTTONDBLCLK 0x0209
#endif
#ifndef MAKEWPARAM
#define MAKEWPARAM(l, h) ((WPARAM)(DWORD)MAKELONG(l, h))
#endif
#ifndef WM_SIZE
#define WM_SIZE 0x0005
#endif
#ifndef WM_SETFOCUS
#define WM_SETFOCUS 0x0007
#define WM_KILLFOCUS 0x0008
#endif
#ifndef MK_LBUTTON
#define MK_LBUTTON 0x0001
#define MK_RBUTTON 0x0002
#define MK_SHIFT 0x0004
#define MK_CONTROL 0x0008
#define MK_MBUTTON 0x0010
#endif
#ifndef VK_RBUTTON
#define VK_RBUTTON 0x02
#define VK_MBUTTON 0x04
#endif
#ifndef IDCANCEL
#define IDCANCEL 2
#define IDABORT 3
#define IDRETRY 4
#define IDIGNORE 5
#define IDYES 6
#define IDNO 7
#endif

namespace port::win32 {

// --- errors -------------------------------------------------------------------------
// Win32 error codes the shims report through SetLastError.
constexpr DWORD kErrorFileNotFound = 2;
constexpr DWORD kErrorPathNotFound = 3;
constexpr DWORD kErrorAccessDenied = 5;
constexpr DWORD kErrorInvalidHandle = 6;
constexpr DWORD kErrorNotEnoughMemory = 8;
constexpr DWORD kErrorNotSupported = 50;
constexpr DWORD kErrorFileExists = 80;
constexpr DWORD kErrorInvalidParameter = 87;
constexpr DWORD kErrorInsufficientBuffer = 122;
constexpr DWORD kErrorModNotFound = 126;
constexpr DWORD kErrorDirNotEmpty = 145;
constexpr DWORD kErrorAlreadyExists = 183;
constexpr DWORD kErrorNoMoreFiles = 18;

// Maps an errno value to the closest Win32 error code.
DWORD ErrorFromErrno(int error);
// SetLastError(ErrorFromErrno(errno)).
void SetLastErrorFromErrno();

// --- text encoding ------------------------------------------------------------------
// The client's "ANSI" code page: 949 (Korean) unless RODECOMP_CODEPAGE says
// otherwise. CP_ACP / CP_THREAD_ACP / CP_OEMCP resolve to it.
UINT AnsiCodePage();
UINT ResolveCodePage(UINT codePage);
bool IsLeadByte(UINT codePage, BYTE byte);
// Conversions between a code page and wchar_t (UTF-32 on Linux). Unmappable
// characters become '?' / U+FFFD like Windows' default characters.
std::wstring ToWide(UINT codePage, std::string_view text);
std::string FromWide(UINT codePage, std::wstring_view text);
std::string AnsiToUtf8(std::string_view text);
std::string Utf8ToAnsi(std::string_view text);
std::string WideToUtf8(std::wstring_view text);
std::wstring Utf8ToWide(std::string_view text);

// --- paths -----------------------------------------------------------------------------
enum class PathEncoding { Ansi, Utf8 };
// Turns a path the client built (backslashes, the ANSI code page, Windows'
// case-insensitive names) into one the host file system understands: converts
// to UTF-8, uses '/', and matches each existing component case-insensitively.
// Absolute POSIX paths without backslashes are returned unchanged.
std::string HostPath(const char* path, PathEncoding encoding = PathEncoding::Ansi);

// libc functions the shims call directly, bypassing the path translation the
// executable applies to Source/'s CRT calls (see HostPathInterpose.c).
extern "C" std::FILE* rodecomp_port_real_fopen(const char* path, const char* mode);

// --- kernel objects -------------------------------------------------------------------
// Every HANDLE the shims hand out points at a HandleBox, so CloseHandle can
// tell real handles from pseudo handles and garbage.
struct KernelObject {
  virtual ~KernelObject() = default;
};
struct HandleBox {
  static constexpr std::uint32_t kMagic = 0x484E444C;  // "HNDL"
  std::uint32_t magic = kMagic;
  std::shared_ptr<KernelObject> object;
};
HANDLE MakeHandle(std::shared_ptr<KernelObject> object);
std::shared_ptr<KernelObject> ObjectFromHandle(HANDLE handle);
template <class T>
std::shared_ptr<T> ObjectAs(HANDLE handle) {
  return std::dynamic_pointer_cast<T>(ObjectFromHandle(handle));
}

// The calling thread's Win32-style thread id (small positive numbers, stable
// for the life of the thread).
DWORD CurrentThreadId();

// --- time -------------------------------------------------------------------------------
// Milliseconds of a monotonic clock (GetTickCount / timeGetTime).
std::uint64_t MonotonicMilliseconds();

// --- modules ---------------------------------------------------------------------------
// Functions of the Windows DLL `ws2_32.dll` by name, with Winsock signatures
// (Network/Connection/Connection.cpp looks up send / recv with
// GetProcAddress); null for others.
FARPROC Ws2Procedure(const char* name);

// --- windows ----------------------------------------------------------------------------
// The SDL window behind an HWND created by CreateWindowExA (null when the
// window is headless). Used by the renderer to create its Vulkan surface.
::SDL_Window* SdlWindowFromHwnd(HWND window);
// Exclusive fullscreen at the display mode closest to width x height, or back
// to a window (Direct3D 9 fullscreen devices, render/d3d9).
bool SetExclusiveFullscreen(HWND window, int width, int height, int refreshRate, bool enable);

}  // namespace port::win32
