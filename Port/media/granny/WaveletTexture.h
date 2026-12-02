// Decoder for Granny2 textures with encoding 3 (Granny's "Bink" texture
// encoding): a wavelet image coder with an adaptive arithmetic coder, used by
// every texture in the Ragnarok .gr2 files.
//
// Written for the port from the decoder in granny-ro-js
// (https://github.com/stitchuuuu/granny-ro-js, MIT licence, Copyright (c)
// 2026 Stitchuuuu), which reports byte-exact results against RAD's
// granny2.dll. See WaveletTexture.cpp for the structure.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace port::granny {

// Decodes one image to RGBA8 (width * height * 4 bytes, R first). `alpha`
// says whether the image has an alpha plane (texture layout with 4 bytes per
// pixel); without one alpha is 255. Returns false with `error` set on
// malformed or unsupported input.
bool DecodeWaveletTexture(std::span<const std::uint8_t> data, std::uint32_t width, std::uint32_t height, bool alpha,
                          std::vector<std::uint8_t>& rgba, std::string& error);

}  // namespace port::granny
