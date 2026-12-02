// Decompressor for the "Oodle0" compression of Granny2 file sections
// (section compression type 1), the only compression in the Ragnarok .gr2
// files (format version 6).
//
// Oodle0 is an LZ77 coder whose tokens go through an adaptive arithmetic
// coder. Written for the port from the description of the format in
// granny-ro-js (https://github.com/stitchuuuu/granny-ro-js, MIT licence,
// Copyright (c) 2026 Stitchuuuu), which reports byte-exact results against
// RAD's granny2.dll. See Oodle0.cpp for the layout.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace port::granny {

// What the decompressor needs from a section header.
struct Oodle0Section {
  std::uint32_t expandedSize = 0;
  // Output offsets where the first and second LZ blocks end ("first 16-bit"
  // and "first 8-bit" data in RAD's naming).
  std::uint32_t first16Bit = 0;
  std::uint32_t first8Bit = 0;
};

// Decompresses one section. Returns false (and sets `error`) on malformed
// input; `output` then holds whatever was decoded.
bool DecompressOodle0(const Oodle0Section& section, std::span<const std::uint8_t> input, std::vector<std::uint8_t>& output,
                      std::string& error);

}  // namespace port::granny
