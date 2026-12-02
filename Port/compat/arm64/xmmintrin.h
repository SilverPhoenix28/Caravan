// arm64 stand-in for <xmmintrin.h>: the SSE intrinsics the client uses, on NEON
// through sse2neon (compat/arm64/PortSse2Neon.h). On the include path only for
// arm64 builds (macOS on Apple Silicon), ahead of the compiler's own x86
// header, so Source/ compiles unchanged.
#pragma once

#include "PortSse2Neon.h"
