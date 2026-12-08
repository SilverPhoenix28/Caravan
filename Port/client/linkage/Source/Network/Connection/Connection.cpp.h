// Port linkage prelude for Source/Network/Connection/Connection.cpp,
// force-included before the unit like the matching build's
// Source/Linkage/Source/Network/Connection/Connection.cpp.h.
//
// Upstream dropped `#include "Network/Packets/PacketLengths.h"` from the unit
// itself: its own prelude includes it, so the matching build still sees
// g_packetLengths. The port does not force-include that prelude (the rest of
// it names MSVC 14.29 STL internals), so this one supplies the include.
#pragma once

#include "Network/Packets/PacketLengths.h"
