// Decoding of granny_texture objects to RGBA8.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "media/granny/Gr2File.h"

namespace port::granny {

struct DecodedTexture {
  std::string fromFileName;
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  bool hasAlpha = false;            // the layout has an alpha channel
  std::vector<std::uint8_t> rgba;   // width * height * 4, R first
};

// Decodes image 0, MIP level 0 of a granny_texture. Supports the raw
// (encoding 1) and wavelet (encoding 3) encodings.
bool DecodeTexture(const Object& texture, DecodedTexture& result, std::string& error);

}  // namespace port::granny
