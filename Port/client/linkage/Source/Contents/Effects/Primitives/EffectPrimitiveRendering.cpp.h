// Port linkage prelude for Source/Contents/Effects/Primitives/EffectPrimitiveRendering.cpp, force-included before the unit.
//
// EffectPrimitiveMotionHelpers.h uses CGameMode in a template without its
// definition. MSVC looks at the body only when it is instantiated.
#pragma once

#include "Client/Mode/CGameMode.h"
