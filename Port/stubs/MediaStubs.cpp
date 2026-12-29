// Stand-in for a proprietary media SDK the original links against: Bink video
// (binkw32.dll), which does not ship with the port. Videos (intro, cut-scenes)
// report that they cannot be opened; the client then skips them. The other
// media SDKs have real replacements: Granny 3D (granny2.dll) in
// Port/media/granny, Miles Sound System (Mss32.dll) in Port/audio.
//
// The functions are declared here with C linkage and the same parameter types
// as the client's header (Resource/Audio/BinkRuntime.h), whose pointer types
// are replaced by void*. That header is not included: it declares the API
// __declspec(dllimport), and a definition next to that declaration is an
// error with MSVC. Pointer and integer parameters are passed identically.
#include <cstdint>

#include "platform/Log.h"

#if defined(_WIN32)
#define PORT_STDCALL __stdcall
#else
#define PORT_STDCALL
#endif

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

void PORT_STDCALL BinkGoto(void*, std::uint32_t, std::int32_t) {}

std::int32_t PORT_STDCALL BinkCopyToBuffer(void*, void*, std::int32_t, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) {
  return 0;
}

std::int32_t PORT_STDCALL BinkPause(void*, std::int32_t) { return 0; }

void PORT_STDCALL BinkSetVolume(void*, std::uint32_t, std::int32_t) {}

void* PORT_STDCALL BinkOpenDirectSound(std::uintptr_t) { return nullptr; }

std::int32_t PORT_STDCALL BinkSetSoundSystem(void* (PORT_STDCALL*)(std::uintptr_t), std::uintptr_t) { return 1; }

}  // extern "C"
