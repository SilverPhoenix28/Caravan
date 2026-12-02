// macOS stand-in for <malloc.h> (glibc and the MSVC CRT have one, Darwin has
// <malloc/malloc.h> and <alloca.h>). The client includes it for _alloca /
// _malloca, which compat/msvc/MsvcCrt.h maps to alloca.
#pragma once

#include <alloca.h>
#include <stdlib.h>
#include <malloc/malloc.h>
