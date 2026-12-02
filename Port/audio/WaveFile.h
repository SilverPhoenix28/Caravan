// In-memory WAV images, the currency of the Miles API the client uses.
//
// The client hands Miles whole files in memory: `AIL_set_sample_file` takes a
// pointer to a RIFF/WAVE image (no length: Miles trusts the header), and the
// decompress functions return a new PCM WAV image. This file parses those
// images and builds new ones; decoding of compressed formats (IMA / MS ADPCM,
// MP3) goes through miniaudio's decoders (dr_wav / dr_mp3).
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace port::audio {

// Miles file types (mss.h, AIL_file_type): the values the client switches on.
enum class FileType : int {
  Unknown = 0,
  PcmWav = 1,     // AILFILETYPE_PCM_WAV
  AdpcmWav = 2,   // AILFILETYPE_ADPCM_WAV (IMA ADPCM)
  Mp3 = 13,       // AILFILETYPE_MPEG_L3_AUDIO
};

// WAVE format tags that matter here.
constexpr std::uint16_t kFormatPcm = 0x0001;
constexpr std::uint16_t kFormatMsAdpcm = 0x0002;
constexpr std::uint16_t kFormatImaAdpcm = 0x0011;
constexpr std::uint16_t kFormatMp3 = 0x0055;

struct WaveInfo {
  std::uint16_t formatTag = 0;
  std::uint16_t channels = 0;
  std::uint32_t rate = 0;
  std::uint16_t bits = 0;
  std::uint16_t blockAlign = 0;
  const std::uint8_t* data = nullptr;  // first byte of the "data" chunk
  std::uint32_t dataSize = 0;
  // Bytes from the start of the image to the end of the data chunk: what a
  // decoder may read. Never more than the RIFF header claims.
  std::size_t imageSize = 0;
};

// Parses a RIFF/WAVE image. `limit` bounds every read; pass the real buffer
// size when it is known, or SIZE_MAX to trust the header like Miles does.
bool ParseWave(const void* image, std::size_t limit, WaveInfo* info);

// AIL_file_type: classifies a file image of `size` bytes.
FileType DetectFileType(const void* image, std::size_t size);

// Decodes `size` bytes of any supported file (WAV in any format dr_wav reads,
// MP3) to interleaved 16-bit PCM at the source rate and channel count.
// Returns false when the data cannot be decoded.
bool DecodeToPcm16(const void* image, std::size_t size, std::vector<std::int16_t>* samples, std::uint32_t* channels,
                   std::uint32_t* rate);

// Decodes a file image (as DecodeToPcm16) to interleaved stereo float frames
// at `rate`. `size` may be SIZE_MAX for a WAV image whose length only its
// header tells (AIL_set_sample_file); raw MP3 data needs its real size.
bool DecodeToFloatStereo(const void* image, std::size_t size, std::uint32_t rate, std::vector<float>* frames);

// Builds a canonical 44-byte-header PCM WAV image of 16-bit samples.
std::vector<std::uint8_t> MakePcm16Wave(const std::int16_t* samples, std::size_t sampleCount, std::uint32_t channels,
                                        std::uint32_t rate);

}  // namespace port::audio
