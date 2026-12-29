// Port linkage prelude for Source/Utility/ClientUtility.cpp, force-included before the unit.
//
// The unit uses std::thread without including <thread>; MSVC 14.29 headers
// pulled it in.
#pragma once

#include <thread>
