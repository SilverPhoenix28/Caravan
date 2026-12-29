// Port linkage prelude for Source/Resource/ResourceMgr.cpp, force-included before the unit.
//
// UINavigationV4Wnd's drawing code lives in this unit, but the animation frame
// counters it uses are defined in the original prelude (separate copies of the
// statics in UINavigationV4Wnd.cpp, as in the original binary).
#pragma once

static int s_navigationBodyFrame = 0;
static int s_navigationAccessoryFrame0 = 0;
static int s_navigationAccessoryFrame1 = 0;
static int s_navigationAccessoryFrame2 = 0;
