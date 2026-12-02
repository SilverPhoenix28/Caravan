// macOS stand-in for <fp.h>, the classic Mac OS floating-point header.
// ThirdParty/libpng/pngpriv.h asks for it whenever TARGET_OS_MAC is defined,
// which Apple's SDK does on every Darwin platform; <math.h> is what it needs.
#pragma once

#include <math.h>
