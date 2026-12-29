// MSVC language extensions used by Source/, mapped for GCC and Clang.
//
// Force-included (through PortPrelude.h) only when the compiler is not MSVC.
// Everything here is a keyword-level mapping; no behaviour is emulated.
#pragma once

#if !defined(_MSC_VER)

// __declspec(x) -> RODECOMP_PORT_DECLSPEC_x. Only the specifiers Source/ uses
// are mapped; an unknown one fails to compile, which is what we want.
#define __declspec(spec) RODECOMP_PORT_DECLSPEC_##spec
#define RODECOMP_PORT_DECLSPEC_noinline __attribute__((noinline))
// /GS buffer checks do not exist outside MSVC.
#define RODECOMP_PORT_DECLSPEC_safebuffers
// Imports from vendor DLLs (Miles, Bink, Granny, ...): the port links its own
// implementations, so plain declarations are right.
#define RODECOMP_PORT_DECLSPEC_dllimport
#define RODECOMP_PORT_DECLSPEC_dllexport
#define RODECOMP_PORT_DECLSPEC_noreturn __attribute__((noreturn))
#define RODECOMP_PORT_DECLSPEC_novtable
// A promise that the function does not throw; same meaning as GCC's attribute.
#define RODECOMP_PORT_DECLSPEC_nothrow __attribute__((nothrow))
#if defined(__cplusplus)
#define RODECOMP_PORT_DECLSPEC_align(bytes) alignas(bytes)
#else
#define RODECOMP_PORT_DECLSPEC_align(bytes) _Alignas(bytes)
#endif

// A hint is enough for the port (always_inline would turn "could not inline"
// into a hard error). `used` matters: several __forceinline functions are real
// standalone functions in the original (they carry FUNCTION IDs) that are
// defined in one .cpp and called from others. MSVC still emits an out-of-line
// copy; GCC/Clang only do so for `inline` functions when forced. The copy has
// vague (weak) linkage, so header-defined helpers do not clash either.
#define __forceinline inline __attribute__((used))

// An optimiser hint; the port does not need it.
#define __assume(condition) static_cast<void>(0)

// Calling conventions are meaningless on x86-64 (one ABI per platform).
#define __stdcall
#define __cdecl
#define __fastcall
#define __thiscall
#define WINAPI
#define WINAPIV
#define APIENTRY
#define CALLBACK
#define PASCAL
#define STDMETHODCALLTYPE

// Sized integer keywords. On MSVC __int64 is the same type as std::int64_t, so
// on LP64 Linux it must be `long` (std::int64_t), not `long long`: otherwise
// std::min(__int64, std::int64_t) and overloads on std::int64_t stop matching.
// "unsigned __int64" then expands to "unsigned long" (std::uint64_t).
#define __int8 char
#define __int16 short
#define __int32 int
#if defined(__LP64__)
#define __int64 long
#else
#define __int64 long long
#endif

// Structured exception handling, used in two places:
//  - Utility/Threading/NThread.cpp: __try { ... } __except (EXCEPTION_EXECUTE_HANDLER) { ... }
//    -> try / catch (...): C++ exceptions are caught; hardware faults are not
//    (they are reported by the port's crash handler instead).
//  - Client/Application/Launcher.cpp: __try { ... } __finally { FreeLibrary } in
//    the duplicate-client process scan. There is no exact macro equivalent of
//    __finally; this mapping runs the block on normal exit and rethrows
//    exceptions, but an early `return` inside __try skips it. In the port those
//    functions only see null GetProcAddress results and a fake module handle,
//    so nothing leaks.
#define __try try
#define __except(filter) catch (...)
#define __finally \
  catch (...) {   \
    throw;        \
  }
#define EXCEPTION_EXECUTE_HANDLER 1
#define EXCEPTION_CONTINUE_SEARCH 0

#endif
