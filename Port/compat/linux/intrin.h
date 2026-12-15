// Linux stand-in for <intrin.h>. MSVC compiler intrinsics; GCC/Clang provide the x86 ones here.
#pragma once

#include <x86intrin.h>

// MSVC's compiler-only memory barrier: stops the compiler from moving loads
// and stores across it, emits no instruction. The client uses it to keep
// MSVC from folding memory accesses (PacketCodecStub, Connection.cpp). An
// empty asm with a "memory" clobber is the GCC / Clang equivalent on every
// architecture. Clang with -fms-extensions has it as a library builtin that,
// as with MSVC's own <intrin.h>, only needs the declaration.
#if defined(__has_builtin) && __has_builtin(_ReadWriteBarrier)
extern "C" void _ReadWriteBarrier(void);
#else
inline void _ReadWriteBarrier() noexcept { __asm__ __volatile__("" ::: "memory"); }
#endif
