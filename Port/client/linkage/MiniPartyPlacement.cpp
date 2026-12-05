// Port replacement unit for Source/UI/Party/MiniPartyPlacement.cpp (see
// RODECOMP_PORT_REPLACED in Port/sources.cmake): the original, plus the
// complete-object constructor symbol Clang leaves out.
//
// CMiniPartyWndSortArea::CMiniPartyWndSortArea is __forceinline and defined
// only here, but UI/Party/MiniPartyManager.cpp calls it (MSVC emits an
// out-of-line copy, like the original executable has). The port maps
// __forceinline to `inline __attribute__((used))`. GCC then emits both
// Itanium constructor variants; Clang emits only the base-object one (C2),
// while the caller references the complete-object one (C1). The class has no
// virtual bases, so the two are the same function: C1 is defined as an alias.
// clang-cl uses the MSVC ABI, which has a single constructor symbol, so it
// needs no alias.
#include "UI/Party/MiniPartyPlacement.cpp"

#if defined(__clang__) && !defined(__APPLE__) && !defined(_MSC_VER)
asm(".weak _ZN21CMiniPartyWndSortAreaC1ERK7tagRECT\n"
    ".set _ZN21CMiniPartyWndSortAreaC1ERK7tagRECT, _ZN21CMiniPartyWndSortAreaC2ERK7tagRECT\n");
#endif
