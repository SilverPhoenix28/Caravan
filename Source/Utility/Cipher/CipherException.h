#ifndef RAGNAROK_SOURCE_UTILITY_CIPHER_CIPHEREXCEPTION_H
#define RAGNAROK_SOURCE_UTILITY_CIPHER_CIPHEREXCEPTION_H

#include <exception>

#if defined(RODECOMP_PORT) && !defined(_MSC_VER)
#include <stdexcept>

using CipherException = std::runtime_error;
#else
using CipherException = std::exception;
#endif

#endif
