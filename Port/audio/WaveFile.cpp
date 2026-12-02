#include "audio/WaveFile.h"

#include <algorithm>
#include <cstdint>
#include <cstring>

#include <miniaudio.h>

namespace port::audio {
namespace {

std::uint16_t ReadU16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }

std::uint32_t ReadU32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) | (static_cast<std::uint32_t>(p[2]) << 16) |
         (static_cast<std::uint32_t>(p[3]) << 24);
}

void WriteU16(std::uint8_t* p, std::uint16_t value) {
  p[0] = static_cast<std::uint8_t>(value);
  p[1] = static_cast<std::uint8_t>(value >> 8);
}

void WriteU32(std::uint8_t* p, std::uint32_t value) {
  for (int i = 0; i < 4; ++i) {
    p[i] = static_cast<std::uint8_t>(value >> (8 * i));
  }
}

// A raw MPEG audio stream: an ID3v2 tag or an MPEG frame sync.
bool LooksLikeMp3(const std::uint8_t* p, std::size_t size) {
  if (size >= 3 && std::memcmp(p, "ID3", 3) == 0) {
    return true;
  }
  return size >= 2 && p[0] == 0xFF && (p[1] & 0xE0) == 0xE0;
}

template <typename T>
bool DecodeWithMiniaudio(const void* data, std::size_t size, ma_encoding_format encoding, ma_format format,
                         std::uint32_t outputChannels, std::uint32_t outputRate, std::vector<T>* samples,
                         std::uint32_t* channels, std::uint32_t* rate) {
  ma_decoder_config config = ma_decoder_config_init(format, outputChannels, outputRate);
  config.encodingFormat = encoding;
  ma_decoder decoder;
  if (ma_decoder_init_memory(data, size, &config, &decoder) != MA_SUCCESS) {
    return false;
  }
  *channels = decoder.outputChannels;
  *rate = decoder.outputSampleRate;
  samples->clear();
  // Some decoders cannot tell the length up front (MP3 without a header), so
  // read in chunks until the end.
  constexpr ma_uint64 kChunkFrames = 4096;
  for (;;) {
    const std::size_t offset = samples->size();
    samples->resize(offset + kChunkFrames * *channels);
    ma_uint64 read = 0;
    const ma_result result = ma_decoder_read_pcm_frames(&decoder, samples->data() + offset, kChunkFrames, &read);
    samples->resize(offset + static_cast<std::size_t>(read) * *channels);
    if (result != MA_SUCCESS || read < kChunkFrames) {
      break;
    }
  }
  ma_decoder_uninit(&decoder);
  return *channels != 0 && *rate != 0;
}

// Picks the decoder for a file image: WAV (any format dr_wav reads), MP3 in a
// WAV wrapper (format 0x55, decoded from its data chunk), or raw MP3.
template <typename T>
bool DecodeImage(const void* image, std::size_t size, ma_format format, std::uint32_t outputChannels, std::uint32_t outputRate,
                 std::vector<T>* samples, std::uint32_t* channels, std::uint32_t* rate) {
  WaveInfo info;
  if (ParseWave(image, size, &info)) {
    if (info.formatTag == kFormatMp3) {
      return DecodeWithMiniaudio(info.data, info.dataSize, ma_encoding_format_mp3, format, outputChannels, outputRate, samples,
                                 channels, rate);
    }
    return DecodeWithMiniaudio(image, info.imageSize, ma_encoding_format_wav, format, outputChannels, outputRate, samples, channels,
                               rate);
  }
  if (size != SIZE_MAX && LooksLikeMp3(static_cast<const std::uint8_t*>(image), size)) {
    return DecodeWithMiniaudio(image, size, ma_encoding_format_mp3, format, outputChannels, outputRate, samples, channels, rate);
  }
  return false;
}

}  // namespace

bool ParseWave(const void* image, std::size_t limit, WaveInfo* info) {
  const auto* p = static_cast<const std::uint8_t*>(image);
  if (p == nullptr || limit < 12 || std::memcmp(p, "RIFF", 4) != 0 || std::memcmp(p + 8, "WAVE", 4) != 0) {
    return false;
  }
  const std::size_t riffEnd = std::min<std::size_t>(limit, static_cast<std::size_t>(ReadU32(p + 4)) + 8);
  *info = WaveInfo{};
  bool haveFormat = false;
  std::size_t offset = 12;
  while (offset + 8 <= riffEnd) {
    const std::uint8_t* chunk = p + offset;
    const std::uint32_t chunkSize = ReadU32(chunk + 4);
    const std::size_t body = offset + 8;
    if (std::memcmp(chunk, "fmt ", 4) == 0 && chunkSize >= 16 && body + 16 <= riffEnd) {
      info->formatTag = ReadU16(p + body);
      info->channels = ReadU16(p + body + 2);
      info->rate = ReadU32(p + body + 4);
      info->blockAlign = ReadU16(p + body + 12);
      info->bits = ReadU16(p + body + 14);
      haveFormat = true;
    } else if (std::memcmp(chunk, "data", 4) == 0) {
      // A data chunk that claims more than the file holds is cut to the file
      // (some RO sounds were written with a stale size).
      const std::size_t available = riffEnd - body;
      info->data = p + body;
      info->dataSize = static_cast<std::uint32_t>(std::min<std::size_t>(chunkSize, available));
      info->imageSize = body + info->dataSize;
      return haveFormat && info->channels != 0 && info->rate != 0;
    }
    // Chunks are padded to an even size.
    offset = body + chunkSize + (chunkSize & 1u);
  }
  return false;
}

FileType DetectFileType(const void* image, std::size_t size) {
  const auto* p = static_cast<const std::uint8_t*>(image);
  if (p == nullptr) {
    return FileType::Unknown;
  }
  WaveInfo info;
  if (ParseWave(image, size, &info)) {
    switch (info.formatTag) {
      case kFormatPcm:
        return FileType::PcmWav;
      case kFormatImaAdpcm:
        return FileType::AdpcmWav;
      case kFormatMp3:
        // MP3 in a WAV wrapper: Miles decodes it through its MP3 ASI codec.
        return FileType::Mp3;
      default:
        // Other formats (MS ADPCM, ...) are passed through as they are; the
        // mixer decodes them when they are played.
        return FileType::Unknown;
    }
  }
  return LooksLikeMp3(p, size) ? FileType::Mp3 : FileType::Unknown;
}

bool DecodeToPcm16(const void* image, std::size_t size, std::vector<std::int16_t>* samples, std::uint32_t* channels,
                   std::uint32_t* rate) {
  return DecodeImage(image, size, ma_format_s16, 0, 0, samples, channels, rate);
}

bool DecodeToFloatStereo(const void* image, std::size_t size, std::uint32_t rate, std::vector<float>* frames) {
  std::uint32_t channels = 0;
  std::uint32_t outputRate = 0;
  return DecodeImage(image, size, ma_format_f32, 2, rate, frames, &channels, &outputRate);
}

std::vector<std::uint8_t> MakePcm16Wave(const std::int16_t* samples, std::size_t sampleCount, std::uint32_t channels,
                                        std::uint32_t rate) {
  const auto dataSize = static_cast<std::uint32_t>(sampleCount * sizeof(std::int16_t));
  std::vector<std::uint8_t> image(44 + dataSize);
  std::uint8_t* p = image.data();
  std::memcpy(p, "RIFF", 4);
  WriteU32(p + 4, 36 + dataSize);
  std::memcpy(p + 8, "WAVEfmt ", 8);
  WriteU32(p + 16, 16);
  WriteU16(p + 20, kFormatPcm);
  WriteU16(p + 22, static_cast<std::uint16_t>(channels));
  WriteU32(p + 24, rate);
  WriteU32(p + 28, rate * channels * 2);
  WriteU16(p + 32, static_cast<std::uint16_t>(channels * 2));
  WriteU16(p + 34, 16);
  std::memcpy(p + 36, "data", 4);
  WriteU32(p + 40, dataSize);
  if (dataSize != 0) {
    std::memcpy(p + 44, samples, dataSize);
  }
  return image;
}

}  // namespace port::audio
