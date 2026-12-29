// Force-included into every C++ unit of Source/ in the port build (never into
// the matching build).
//
// The decompiled code was written against MSVC 14.29's standard library, whose
// headers pulled in more of each other than newer MSVC STLs or libstdc++ do.
// Headers listed here are ones some unit uses without including directly; each
// entry names a unit that needs it, so the list can shrink if Source/ adds the
// include itself.
#pragma once

#ifdef __cplusplus

// GCC / Clang: MSVC keywords (__declspec, __forceinline, calling conventions)
// and the MSVC-only C runtime functions (*_s, _stricmp, _itoa, ...).
#if !defined(_MSC_VER)
#include "msvc/MsvcExtensions.h"
#include "msvc/MsvcCrt.h"
#endif

// UI/Text/UIBroadcastBalloon.h and Client/Mode/GameModePackets.cpp use
// std::chrono::system_clock via <__msvc_chrono.hpp> / <xtimec.h>, which only
// declared it in MSVC 14.29.
#include <chrono>

// MSVC 14.29 headers included <list> and <cmath> from <string>/<vector>/<map>;
// about 150 units use std::list or std::round / std::fabs without including them.
#include <cmath>
#include <list>
#include <utility>

// Used without a direct include since the rodecomp sync up to 588ab0304; which
// other headers bring them in differs between libstdc++, libc++ and MSVC:
//   <bit>           Render/DX9/RendererFogDX9.cpp (std::bit_cast)
//   <format>        Client/Mode/GameModeNotices.cpp, UI/Quest/UIRenewQuestUI.cpp
//   <functional>    Render/Textures/SpriteAtlas.cpp (std::hash)
//   <iterator>      UI/Enchant/UIEnchantUI.cpp (std::advance)
//   <memory>        Archive/GPak.cpp (std::shared_ptr)
//   <tuple>         Render/DX9/GroundQueuesDX9.cpp (std::tie)
//   <typeinfo>      UI/Window/FrameFocus.cpp (typeid)
//   <unordered_map> Contents/Effects/Particles/CharacterParticleBundle.cpp
#include <bit>
#include <format>
#include <functional>
#include <iterator>
#include <memory>
#include <tuple>
#include <typeinfo>
#include <unordered_map>

// _Xtime_get_ticks is an MSVC STL internal (100 ns ticks since 1970-01-01 UTC).
// Client/Mode/GameMode.cpp, Contents/Schedule/TimeScheduler.cpp and
// UI/CashEmotion/UICashEmotionWnd.cpp declare it themselves without noexcept,
// which clashes with newer MSVC STLs, and Linux has no such function. The STL's
// own declaration is pulled in first (MSVC only), then the name is redirected to
// the port's implementation (Port/compat/XtimeTicks.cpp).
#if defined(_MSC_VER)
#include <xtimec.h>
#endif
#define _Xtime_get_ticks rodecomp_port_xtime_get_ticks
// Same signature as the units' own declarations, so those stay valid; units
// that relied on the STL's declaration get this one.
extern "C" long long rodecomp_port_xtime_get_ticks();

// Client/Mode/GameMode.cpp calls the /GS range-check handler directly, as the
// original binary does. cl knows the name without a declaration; clang-cl does
// not, so declare the vcruntime export (gs_report.c) for it. GCC / Clang get
// a stand-in from msvc/MsvcCrt.h instead.
#if defined(_MSC_VER) && defined(__clang__)
extern "C" __declspec(noreturn) void __cdecl __report_rangecheckfailure(void);
#endif

// clang-cl: functions defined __forceinline in one .cpp and called from
// others (Replay::Record, CWorld::AddPcPosUnindexed, ...) are real standalone
// functions in the original, and cl emits an out-of-line copy of them.
// clang-cl does not, so the link fails; map the keyword the way
// msvc/MsvcExtensions.h does for GCC / Clang.
// On COFF, `used` also becomes a /INCLUDE: directive, so it must not reach the
// Windows SDK's own inline functions (MapViewOfFile2 would pull in
// MapViewOfFileNuma2 from onecore.lib). The SDK spells them FORCEINLINE,
// which it defines only #ifndef FORCEINLINE; define it first with what
// clang-cl's keyword means, without `used`.
#if defined(_MSC_VER) && defined(__clang__)
#define FORCEINLINE inline __attribute__((always_inline))
#define __forceinline inline __attribute__((used))
#endif

// std::uniform_int_distribution / std::shuffle with MSVC 14.29's results (GRF
// keys and the PIN keypad depend on them), on every compiler. See
// msvc/Msvc1429Random.h. The real headers come first, so nothing the standard
// library declares is renamed by the macro below.
#include <algorithm>
#include <random>
#include "msvc/Msvc1429Random.h"

namespace std {
// More constrained than the library's own std::shuffle (same parameters), so
// overload resolution picks it for every call.
template <class RandomIt, class Urng>
  requires true
void shuffle(RandomIt first, RandomIt last, Urng&& engine) {
  ::rodecomp::msvc1429::shuffle(first, last, std::forward<Urng>(engine));
}

template <class T = int>
using rodecomp_msvc1429_uniform_int_distribution = ::rodecomp::msvc1429::uniform_int_distribution<T>;
}  // namespace std

#define uniform_int_distribution rodecomp_msvc1429_uniform_int_distribution

#endif
