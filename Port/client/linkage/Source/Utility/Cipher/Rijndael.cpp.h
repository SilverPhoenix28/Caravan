// Port linkage prelude for Source/Utility/Cipher/Rijndael.cpp, force-included before the unit.
//
// The unit throws std::exception(const char*), an MSVC extension.
#pragma once

#include "msvc/MsvcException.h"
