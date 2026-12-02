// PORT_NO_DESTROY: a global that is never destroyed.
//
// The client's own static destructors (PakRegistry unmapping its GRF view,
// ...) call into the port after main() returns, in an order C++ leaves
// unspecified across files, so process-wide port state they may reach must
// outlive them. For the shims' global mutexes this matters on macOS: libc++
// locks a destroyed pthread mutex with EINVAL and throws
// std::system_error("mutex lock failed"), while glibc happens to tolerate it.
//
// Clang's no_destroy keeps the variable's (constant) initialization and drops
// only its destructor. Other compilers get the plain variable.
#pragma once

#if defined(__clang__)
#define PORT_NO_DESTROY [[clang::no_destroy]]
#else
#define PORT_NO_DESTROY
#endif
