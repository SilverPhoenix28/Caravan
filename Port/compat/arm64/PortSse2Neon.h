// The SSE intrinsics of Source/ on arm64 (NEON), from sse2neon
// (https://github.com/DLTcollab/sse2neon, MIT licence; pinned in
// cmake/PortDependencies.cmake).
//
// What the client uses: 128-bit integer loads, stores, XOR, 64-bit adds and
// shifts (GRF / message-table ciphers), scalar float sqrt (math, UI), and
// _mm_prefetch / _mm_malloc. None of them depends on the x86 rounding mode.
#pragma once

#if !defined(__aarch64__) && !defined(_M_ARM64)
#error "compat/arm64 is only for arm64 builds"
#endif

#include <sse2neon.h>
