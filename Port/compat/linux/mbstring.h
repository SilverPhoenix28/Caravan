// Linux replacement for MSVC's <mbstring.h>: the multibyte-string functions the
// client uses, implemented in Port/compat against the active code page
// (CP949 by default, see _setmbcp), like the MSVC runtime.
#pragma once

#include <cstddef>

#define _MBC_SINGLE 0
#define _MBC_LEAD 1
#define _MBC_TRAIL 2
#define _MBC_ILLEGAL (-1)

extern "C" {
unsigned char* rodecomp_port_mbsstr(const unsigned char* text, const unsigned char* search);
int _mbsbtype(const unsigned char* text, std::size_t count);
int _ismbblead(unsigned int byte);
}

// MSVC's C++ overloads keep the constness of the argument.
inline const unsigned char* _mbsstr(const unsigned char* text, const unsigned char* search) {
  return rodecomp_port_mbsstr(text, search);
}
inline unsigned char* _mbsstr(unsigned char* text, const unsigned char* search) {
  return rodecomp_port_mbsstr(text, search);
}
