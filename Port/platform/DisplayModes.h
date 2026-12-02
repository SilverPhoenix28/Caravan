// Display mode enumeration for the options window (replaces the Direct3D
// adapter mode list of Source/Render/Device/DisplayMode.cpp).
#pragma once

#include <vector>

namespace port {

struct DisplaySize {
  unsigned width;
  unsigned height;
};

// Fullscreen sizes of the primary display, unsorted, possibly with duplicates.
// Windows: EnumDisplaySettings. Elsewhere: SDL (initialises SDL's video
// subsystem if needed).
std::vector<DisplaySize> EnumerateDisplaySizes();

}  // namespace port
