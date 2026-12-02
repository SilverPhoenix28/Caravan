// Port implementation of MSVC's _Xtime_get_ticks (see PortPrelude.h).
#include <chrono>
#include <ratio>

// The same unit and epoch as the MSVC STL: 100 ns ticks since 1970-01-01 UTC
// (GetSystemTimePreciseAsFileTime minus the 1601 -> 1970 offset).
extern "C" long long rodecomp_port_xtime_get_ticks() {
  using Ticks = std::chrono::duration<long long, std::ratio<1, 10'000'000>>;
  return std::chrono::duration_cast<Ticks>(std::chrono::system_clock::now().time_since_epoch()).count();
}
