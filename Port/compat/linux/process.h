// Linux replacement for MSVC's <process.h>: _beginthreadex (std::thread based,
// in Port/compat).
#pragma once

#include "windows.h"

extern "C" {
std::uintptr_t _beginthreadex(void* security, unsigned stackSize, unsigned (*start)(void*), void* argument, unsigned flags,
                              unsigned* threadId);
void _endthreadex(unsigned code);
}
