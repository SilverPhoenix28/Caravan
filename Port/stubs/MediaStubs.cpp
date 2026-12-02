// Stand-ins for the proprietary media SDKs the original links against:
// Bink video (binkw32.dll) and Miles Sound System (Mss32.dll). Neither ships
// with the port. Granny 3D (granny2.dll) has a real replacement in
// Port/media/granny.
//
// - Bink: videos (intro, cut-scenes) report that they cannot be opened; the
//   client then skips them.
// - Miles: a silent driver. Sample and stream handles exist so the sound
//   manager initialises, every sound reports "done" at once. Real audio on
//   miniaudio replaces this in phase 7.
//
// The functions are declared here with C linkage and the same parameter types
// as the client's headers (Resource/Audio/BinkRuntime.h, Contents/Sound/
// SoundMgr.cpp), whose pointer types are
// replaced by void*. Those headers are not included: they declare the API
// __declspec(dllimport), and a definition next to that declaration is an
// error with MSVC. Pointer and integer parameters are passed identically.
#include <cstdint>

#include "platform/Log.h"

#if defined(_WIN32)
#define PORT_STDCALL __stdcall
#else
#define PORT_STDCALL
#endif

namespace {

// Distinct addresses for handles the client only compares against null.
unsigned char g_milesDriver;
unsigned char g_milesSamples[256];

// Miles sample / stream status (mss.h).
constexpr unsigned kSmpDone = 2;

}  // namespace

extern "C" {

// --- Bink -----------------------------------------------------------------------------

void* PORT_STDCALL BinkOpen(const char* name, std::uint32_t) {
  PORT_LOG_INFO("Bink video not available in the port, skipping %s", name != nullptr ? name : "(null)");
  return nullptr;
}

void PORT_STDCALL BinkClose(void*) {}

char* PORT_STDCALL BinkGetError() {
  static char message[] = "Bink is not available in this build";
  return message;
}

std::int32_t PORT_STDCALL BinkWait(void*) { return 0; }

std::int32_t PORT_STDCALL BinkDoFrame(void*) { return 0; }

std::int32_t PORT_STDCALL BinkShouldSkip(void*) { return 0; }

void PORT_STDCALL BinkNextFrame(void*) {}

std::int32_t PORT_STDCALL BinkCopyToBuffer(void*, void*, std::int32_t, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) {
  return 0;
}

std::int32_t PORT_STDCALL BinkPause(void*, std::int32_t) { return 0; }

void PORT_STDCALL BinkSetVolume(void*, std::uint32_t, std::int32_t) {}

void* PORT_STDCALL BinkOpenDirectSound(std::uintptr_t) { return nullptr; }

std::int32_t PORT_STDCALL BinkSetSoundSystem(void* (PORT_STDCALL*)(std::uintptr_t), std::uintptr_t) { return 1; }

// --- Miles (silent) ---------------------------------------------------------------------

int PORT_STDCALL AIL_startup() { return 1; }

void PORT_STDCALL AIL_shutdown() {}

const char* PORT_STDCALL AIL_set_redist_directory(const char* directory) { return directory; }

int PORT_STDCALL AIL_set_preference(unsigned, int value) { return value; }

void* PORT_STDCALL AIL_open_digital_driver(unsigned rate, int bits, int channels, unsigned) {
  PORT_LOG_INFO("Audio: silent driver (%u Hz, %d bit, %d channel(s)); real audio is phase 7", rate, bits, channels);
  return &g_milesDriver;
}

void PORT_STDCALL AIL_close_digital_driver(void*) {}

void* PORT_STDCALL AIL_allocate_sample_handle(void*) {
  static unsigned next = 0;
  return &g_milesSamples[next++ % sizeof(g_milesSamples)];
}

void PORT_STDCALL AIL_release_sample_handle(void*) {}

void PORT_STDCALL AIL_init_sample(void*) {}

int PORT_STDCALL AIL_set_sample_file(void*, const void*, int) { return 1; }

unsigned PORT_STDCALL AIL_sample_status(void*) { return kSmpDone; }

void PORT_STDCALL AIL_set_sample_volume(void*, int) {}

void PORT_STDCALL AIL_start_sample(void*) {}

void PORT_STDCALL AIL_end_sample(void*) {}

// Streams (background music) cannot be opened; the client checks for null.
void* PORT_STDCALL AIL_open_stream(void*, const char*, int) { return nullptr; }

void PORT_STDCALL AIL_close_stream(void*) {}

unsigned PORT_STDCALL AIL_stream_status(void*) { return kSmpDone; }

void PORT_STDCALL AIL_set_stream_loop_count(void*, int) {}

int PORT_STDCALL AIL_stream_volume(void*) { return 0; }

void PORT_STDCALL AIL_set_stream_volume(void*, int) {}

void PORT_STDCALL AIL_pause_stream(void*, int) {}

void PORT_STDCALL AIL_start_stream(void*) {}

// No 3D providers: the sound manager then stays in 2D mode.
int PORT_STDCALL AIL_enumerate_3D_providers(std::uint32_t*, std::uint32_t*, const char**) { return 0; }

int PORT_STDCALL AIL_open_3D_provider(std::uint32_t) { return 1; }

void PORT_STDCALL AIL_close_3D_provider(std::uint32_t) {}

int PORT_STDCALL AIL_3D_speaker_type(std::uint32_t) { return -1; }

void PORT_STDCALL AIL_set_3D_speaker_type(std::uint32_t, int) {}

void* PORT_STDCALL AIL_open_3D_listener(std::uint32_t) { return nullptr; }

void PORT_STDCALL AIL_close_3D_listener(void*) {}

void* PORT_STDCALL AIL_allocate_3D_sample_handle(std::uint32_t) { return nullptr; }

void PORT_STDCALL AIL_release_3D_sample_handle(void*) {}

int PORT_STDCALL AIL_set_3D_sample_file(void*, const void*) { return 0; }

unsigned PORT_STDCALL AIL_3D_sample_status(void*) { return kSmpDone; }

void PORT_STDCALL AIL_set_3D_sample_volume(void*, int) {}

void PORT_STDCALL AIL_start_3D_sample(void*) {}

void PORT_STDCALL AIL_end_3D_sample(void*) {}

int PORT_STDCALL AIL_3D_room_type(std::uint32_t) { return 0; }

void PORT_STDCALL AIL_set_3D_room_type(void*, int) {}

void PORT_STDCALL AIL_set_3D_sample_distances(void*, float, float) {}

void PORT_STDCALL AIL_set_3D_sample_effects_level(void*, float) {}

void PORT_STDCALL AIL_set_3D_position(void*, float, float, float) {}

void PORT_STDCALL AIL_set_3D_orientation(void*, float, float, float, float, float, float) {}

// Wave decoding reports "unknown file type", so sounds are never decoded.
int PORT_STDCALL AIL_file_type(const void*, unsigned) { return 0; }

int PORT_STDCALL AIL_WAV_info(const void*, void*) { return 0; }

int PORT_STDCALL AIL_decompress_ADPCM(const void*, void**, unsigned*) { return 0; }

int PORT_STDCALL AIL_decompress_ASI(const void*, unsigned, const char*, void**, unsigned*, void*) { return 0; }

void PORT_STDCALL AIL_mem_free_lock(void*) {}

}  // extern "C"
