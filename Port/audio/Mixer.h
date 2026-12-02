// The port's sound output: a small software mixer on a miniaudio device,
// shaped after what the client asks of Miles Sound System (Mss32.dll).
//
// The client (Source/Contents/Sound/SoundMgr.cpp) uses three kinds of objects:
//  - samples: short sounds from WAV images in memory, a fixed pool of handles
//    it polls for "done" to find a free one;
//  - 3D samples: the same with a position relative to the listener, rendered
//    the way Miles' "Fast 2D Positional Audio" provider does (distance
//    attenuation and left/right panning, no HRTF, no rooms);
//  - streams: background music decoded from files on disk (BGM/*.mp3), with
//    a loop count, pause and a volume that a fade thread changes.
// Volumes are Miles' 0..127 scale. Every call is thread-safe: the client's
// fade thread changes stream volumes while the main thread plays sounds.
//
// When no audio device can be opened (headless CI, a machine without sound,
// or RODECOMP_AUDIO=0), the mixer runs silent: sounds report "done" at once,
// so the client behaves as if they had played. RODECOMP_AUDIO=null uses
// miniaudio's null backend instead: no output, but sounds take their real
// time (tests).
#pragma once

#include <cstdint>

namespace port::audio {

// Miles sample / stream states (mss.h SMP_*), as the client compares them.
enum class Status : unsigned {
  Free = 1,
  Done = 2,
  Playing = 4,
  Stopped = 8,  // paused
};

struct Sample;
struct Stream;

struct Vector3 {
  float x = 0.0f;
  float y = 0.0f;
  float z = 0.0f;
};

class Mixer {
 public:
  static Mixer& Instance();

  // Opens the output device. `requestedRate` is the client's driver rate,
  // logged only: the device runs at its native rate and every sound is
  // resampled to it. Returns false only if the mixer cannot run at all;
  // without a device it runs silent and still returns true.
  bool Open(unsigned requestedRate, int requestedBits, int requestedChannels);
  void Close();
  bool IsOpen() const;
  bool IsSilent() const;
  std::uint32_t DeviceRate() const;

  // --- Samples (2D and 3D) ---
  Sample* AllocateSample(bool positional);
  void ReleaseSample(Sample* sample);
  // Stops the sample and drops its sound (AIL_init_sample).
  void ResetSample(Sample* sample);
  // Decodes a WAV image for the sample (stops it first). False when the image
  // cannot be decoded.
  bool SetSampleWave(Sample* sample, const void* image);
  void SetSampleVolume(Sample* sample, int volume);
  void SetSamplePosition(Sample* sample, const Vector3& position);
  void SetSampleDistances(Sample* sample, float maximum, float minimum);
  void StartSample(Sample* sample);
  void EndSample(Sample* sample);
  Status SampleStatus(Sample* sample);

  // Orientation of the listener, which stays at the origin (the client gives
  // sample positions relative to the player).
  void SetListenerOrientation(const Vector3& forward, const Vector3& up);

  // --- Streams ---
  // Opens a file for streaming (path as the client gives it, relative to the
  // data folder). Null when it cannot be opened or decoded.
  Stream* OpenStream(const char* path);
  void CloseStream(Stream* stream);
  void StartStream(Stream* stream);
  void PauseStream(Stream* stream, bool paused);
  // Miles semantics: 0 loops forever, n plays n times.
  void SetStreamLoopCount(Stream* stream, int count);
  void SetStreamVolume(Stream* stream, int volume);
  int StreamVolume(Stream* stream);
  Status StreamStatus(Stream* stream);

  Mixer(const Mixer&) = delete;
  Mixer& operator=(const Mixer&) = delete;

  // Internal (Mixer.cpp); public so the device callback can reach it.
  struct State;

 private:
  Mixer();
  ~Mixer();
  void ReleaseContext();

  State* m_state;
};

// Miles' 0..127 volume as a linear gain.
float VolumeToGain(int volume);

// Gains for a positional sound at `position` (relative to the listener) heard
// by a listener facing `forward` with `up` above, Miles fast-2D style: full
// volume within `minimum`, then minimum / distance, silent beyond `maximum`;
// panned by the side the sound is on. Exposed for tests.
void PositionalGains(const Vector3& position, const Vector3& forward, const Vector3& up, float maximum, float minimum,
                     float* left, float* right);

}  // namespace port::audio
