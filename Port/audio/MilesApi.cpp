// The Miles Sound System API (Mss32.dll) that the client imports, on the
// port's mixer (Port/audio/Mixer.h).
//
// Only the 47 functions the client calls exist, with the behaviour it relies
// on (Source/Contents/Sound/SoundMgr.cpp, Source/Resource/Audio/WaveResource.cpp):
//  - one digital driver; its rate / bits / channels are logged, the device
//    runs at its native format;
//  - sample handles play WAV images (PCM, IMA / MS ADPCM, MP3 in WAV);
//  - one 3D provider, "Miles Fast 2D Positional Audio", the only one the
//    client looks for: distance attenuation and panning, no rooms (room type
//    -1, so the client skips room effects), speaker type ignored;
//  - streams play files from the data folder (BGM/*.mp3);
//  - AIL_decompress_ADPCM / AIL_decompress_ASI return 16-bit PCM WAV images
//    allocated with malloc, freed by AIL_mem_free_lock, as Miles does.
//
// Compiled with the client glue: the client declares these functions
// __declspec(dllimport) and MSVC binds the imports to these definitions.
// The declarations repeat the client's parameter types (pointer types it does
// not share are void*); its headers cannot be included here, a definition
// next to a dllimport declaration is an error with MSVC.
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "Resource/Audio/MilesRuntime.h"
#include "audio/Mixer.h"
#include "audio/WaveFile.h"
#include "features/CaravanHooks.h"
#include "platform/Log.h"

#if defined(_WIN32)
#define PORT_STDCALL __stdcall
#else
#define PORT_STDCALL
#endif

namespace {

using port::audio::Mixer;
using port::audio::Sample;
using port::audio::Stream;
using port::audio::Vector3;

// Tokens for the objects the client only passes back: the driver and the
// 3D listener (the listener is the only non-sample target of
// AIL_set_3D_orientation / AIL_set_3D_position).
unsigned char g_driver;
unsigned char g_listener;

constexpr MilesProvider kFast2DProvider = 1;
constexpr char kFast2DProviderName[] = "Miles Fast 2D Positional Audio";

// M3D_NOERR
constexpr int kNoError = 0;

bool IsListener(const void* handle) { return handle == &g_listener; }

Sample* AsSample(void* handle) { return handle != nullptr && !IsListener(handle) ? static_cast<Sample*>(handle) : nullptr; }

// Copies a PCM WAV image into a malloc'd block (freed by AIL_mem_free_lock).
int ReturnWave(const std::vector<std::int16_t>& samples, std::uint32_t channels, std::uint32_t rate, void** out, unsigned* outSize) {
  const std::vector<std::uint8_t> image = port::audio::MakePcm16Wave(samples.data(), samples.size(), channels, rate);
  void* block = std::malloc(image.size());
  if (block == nullptr) {
    *out = nullptr;
    return 0;
  }
  std::memcpy(block, image.data(), image.size());
  *out = block;
  if (outSize != nullptr) {
    *outSize = static_cast<unsigned>(image.size());
  }
  return 1;
}

}  // namespace

extern "C" {

// --- Library and driver ---------------------------------------------------------------

int PORT_STDCALL AIL_startup() { return 1; }

void PORT_STDCALL AIL_shutdown() { Mixer::Instance().Close(); }

const char* PORT_STDCALL AIL_set_redist_directory(const char* directory) { return directory; }

int PORT_STDCALL AIL_set_preference(unsigned, int value) { return value; }

void* PORT_STDCALL AIL_open_digital_driver(unsigned rate, int bits, int channels, unsigned) {
  return Mixer::Instance().Open(rate, bits, channels) ? &g_driver : nullptr;
}

void PORT_STDCALL AIL_close_digital_driver(void*) { Mixer::Instance().Close(); }

// --- 2D samples ---------------------------------------------------------------------------

void* PORT_STDCALL AIL_allocate_sample_handle(void*) { return Mixer::Instance().AllocateSample(false); }

void PORT_STDCALL AIL_release_sample_handle(void* sample) { Mixer::Instance().ReleaseSample(static_cast<Sample*>(sample)); }

void PORT_STDCALL AIL_init_sample(void* sample) { Mixer::Instance().ResetSample(static_cast<Sample*>(sample)); }

int PORT_STDCALL AIL_set_sample_file(void* sample, const void* image, int) {
  return Mixer::Instance().SetSampleWave(static_cast<Sample*>(sample), image) ? 1 : 0;
}

unsigned PORT_STDCALL AIL_sample_status(void* sample) {
  return static_cast<unsigned>(Mixer::Instance().SampleStatus(static_cast<Sample*>(sample)));
}

void PORT_STDCALL AIL_set_sample_volume(void* sample, int volume) {
  Mixer::Instance().SetSampleVolume(static_cast<Sample*>(sample), volume);
}

void PORT_STDCALL AIL_start_sample(void* sample) { Mixer::Instance().StartSample(static_cast<Sample*>(sample)); }

void PORT_STDCALL AIL_end_sample(void* sample) { Mixer::Instance().EndSample(static_cast<Sample*>(sample)); }

// --- Streams ------------------------------------------------------------------------------

void* PORT_STDCALL AIL_open_stream(void*, const char* name, int) {
  return Mixer::Instance().OpenStream(CaravanCustomPath(name));
}

void PORT_STDCALL AIL_close_stream(void* stream) { Mixer::Instance().CloseStream(static_cast<Stream*>(stream)); }

unsigned PORT_STDCALL AIL_stream_status(void* stream) {
  return static_cast<unsigned>(Mixer::Instance().StreamStatus(static_cast<Stream*>(stream)));
}

void PORT_STDCALL AIL_set_stream_loop_count(void* stream, int count) {
  Mixer::Instance().SetStreamLoopCount(static_cast<Stream*>(stream), count);
}

int PORT_STDCALL AIL_stream_volume(void* stream) { return Mixer::Instance().StreamVolume(static_cast<Stream*>(stream)); }

void PORT_STDCALL AIL_set_stream_volume(void* stream, int volume) {
  Mixer::Instance().SetStreamVolume(static_cast<Stream*>(stream), volume);
}

void PORT_STDCALL AIL_pause_stream(void* stream, int paused) {
  Mixer::Instance().PauseStream(static_cast<Stream*>(stream), paused != 0);
}

void PORT_STDCALL AIL_start_stream(void* stream) { Mixer::Instance().StartStream(static_cast<Stream*>(stream)); }

// --- 3D provider, listener and samples --------------------------------------------------

int PORT_STDCALL AIL_enumerate_3D_providers(MilesEnumeration* next, MilesProvider* provider, const char** name) {
  if (next == nullptr || *next != 0) {
    return 0;
  }
  *next = 1;
  if (provider != nullptr) {
    *provider = kFast2DProvider;
  }
  if (name != nullptr) {
    *name = kFast2DProviderName;
  }
  return 1;
}

int PORT_STDCALL AIL_open_3D_provider(MilesProvider provider) { return provider == kFast2DProvider ? kNoError : 1; }

void PORT_STDCALL AIL_close_3D_provider(MilesProvider) {}

// The fast 2D provider renders to the driver's two channels whatever the
// speaker setup (AIL_3D_SPEAKER_2 = 0).
int PORT_STDCALL AIL_3D_speaker_type(MilesProvider) { return 0; }

void PORT_STDCALL AIL_set_3D_speaker_type(MilesProvider, int) {}

void* PORT_STDCALL AIL_open_3D_listener(MilesProvider) { return &g_listener; }

void PORT_STDCALL AIL_close_3D_listener(void*) {}

void* PORT_STDCALL AIL_allocate_3D_sample_handle(MilesProvider) { return Mixer::Instance().AllocateSample(true); }

void PORT_STDCALL AIL_release_3D_sample_handle(void* sample) { Mixer::Instance().ReleaseSample(AsSample(sample)); }

int PORT_STDCALL AIL_set_3D_sample_file(void* sample, const void* image) {
  return Mixer::Instance().SetSampleWave(AsSample(sample), image) ? 1 : 0;
}

unsigned PORT_STDCALL AIL_3D_sample_status(void* sample) {
  return static_cast<unsigned>(Mixer::Instance().SampleStatus(AsSample(sample)));
}

void PORT_STDCALL AIL_set_3D_sample_volume(void* sample, int volume) { Mixer::Instance().SetSampleVolume(AsSample(sample), volume); }

void PORT_STDCALL AIL_start_3D_sample(void* sample) { Mixer::Instance().StartSample(AsSample(sample)); }

void PORT_STDCALL AIL_end_3D_sample(void* sample) { Mixer::Instance().EndSample(AsSample(sample)); }

// No room (reverb) support, like the fast 2D provider: the client then never
// sets a room type. The client passes the provider id as a pointer here.
int PORT_STDCALL AIL_3D_room_type(void*) { return -1; }

void PORT_STDCALL AIL_set_3D_room_type(void*, int) {}

void PORT_STDCALL AIL_set_3D_sample_distances(void* sample, float maximum, float minimum) {
  Mixer::Instance().SetSampleDistances(AsSample(sample), maximum, minimum);
}

// Reverb send level: no effects in the fast 2D provider.
void PORT_STDCALL AIL_set_3D_sample_effects_level(void*, float) {}

void PORT_STDCALL AIL_set_3D_position(void* object, float x, float y, float z) {
  if (IsListener(object)) {
    // The listener stays at the origin; the client never moves it.
    return;
  }
  Mixer::Instance().SetSamplePosition(AsSample(object), Vector3{x, y, z});
}

void PORT_STDCALL AIL_set_3D_orientation(void* object, float forwardX, float forwardY, float forwardZ, float upX, float upY, float upZ) {
  // Only the listener's orientation matters: samples are omnidirectional.
  if (IsListener(object)) {
    Mixer::Instance().SetListenerOrientation(Vector3{forwardX, forwardY, forwardZ}, Vector3{upX, upY, upZ});
  }
}

// --- Decoding ------------------------------------------------------------------------------

int PORT_STDCALL AIL_file_type(const void* image, unsigned size) {
  return static_cast<int>(port::audio::DetectFileType(image, size));
}

int PORT_STDCALL AIL_WAV_info(const void* image, MilesSoundInfo* info) {
  port::audio::WaveInfo wave;
  if (info == nullptr || !port::audio::ParseWave(image, SIZE_MAX, &wave)) {
    return 0;
  }
  info->format = wave.formatTag;
  info->data = wave.data;
  info->dataLength = wave.dataSize;
  info->rate = wave.rate;
  info->bits = wave.bits;
  info->channels = wave.channels;
  info->samples = 0;  // not used by the client
  info->blockSize = wave.blockAlign;
  info->initial = image;
  return 1;
}

int PORT_STDCALL AIL_decompress_ADPCM(const MilesSoundInfo* info, void** out, unsigned* outSize) {
  if (out == nullptr) {
    return 0;
  }
  *out = nullptr;
  if (info == nullptr || info->initial == nullptr || info->data == nullptr) {
    return 0;
  }
  // The whole file up to the end of its data chunk.
  const auto* begin = static_cast<const std::uint8_t*>(info->initial);
  const auto* end = static_cast<const std::uint8_t*>(info->data) + info->dataLength;
  std::vector<std::int16_t> samples;
  std::uint32_t channels = 0;
  std::uint32_t rate = 0;
  if (end <= begin || !port::audio::DecodeToPcm16(begin, static_cast<std::size_t>(end - begin), &samples, &channels, &rate)) {
    PORT_LOG_WARN("Audio: cannot decode an ADPCM sound");
    return 0;
  }
  return ReturnWave(samples, channels, rate, out, outSize);
}

int PORT_STDCALL AIL_decompress_ASI(const void* image, unsigned size, const char* name, void** out, unsigned* outSize, void*) {
  if (out == nullptr) {
    return 0;
  }
  *out = nullptr;
  std::vector<std::int16_t> samples;
  std::uint32_t channels = 0;
  std::uint32_t rate = 0;
  if (image == nullptr || !port::audio::DecodeToPcm16(image, size, &samples, &channels, &rate)) {
    PORT_LOG_WARN("Audio: cannot decode %s", name != nullptr ? name : "(a sound)");
    return 0;
  }
  return ReturnWave(samples, channels, rate, out, outSize);
}

void PORT_STDCALL AIL_mem_free_lock(void* block) { std::free(block); }

}  // extern "C"
