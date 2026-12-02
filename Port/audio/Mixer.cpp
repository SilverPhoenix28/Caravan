#include "audio/Mixer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <mutex>
#include <vector>

#include <miniaudio.h>

#include "audio/WaveFile.h"
#include "platform/Log.h"

namespace port::audio {

struct Sample {
  bool positional = false;
  Status status = Status::Done;
  std::vector<float> frames;  // interleaved stereo at the device rate
  std::size_t cursor = 0;     // in frames
  int volume = 127;
  Vector3 position;
  float maximumDistance = std::numeric_limits<float>::max();
  float minimumDistance = 1.0f;
};

struct Stream {
  ma_decoder decoder{};
  Status status = Status::Done;
  bool started = false;
  int loopCount = 1;   // as set by the client: 0 = forever
  int loopsLeft = 1;   // plays left including the current one (forever: 0)
  int volume = 127;
};

struct Mixer::State {
  std::mutex mutex;
  bool open = false;
  bool deviceRunning = false;
  ma_device device{};
  ma_context context{};  // only for RODECOMP_AUDIO=null
  bool ownContext = false;
  std::uint32_t rate = 44100;
  std::vector<Sample*> samples;
  std::vector<Stream*> streams;
  Vector3 listenerForward{0.0f, 0.0f, 1.0f};
  Vector3 listenerUp{0.0f, 1.0f, 0.0f};
  std::vector<float> scratch;  // stream decoding buffer, used by the audio thread only
};

namespace {

// RODECOMP_AUDIO: "0" / "off" runs silent without a device; "null" uses
// miniaudio's null backend, which consumes sound in real time without output
// (tests: sounds finish like on a real device).
enum class AudioSetting { Default, Off, Null };

AudioSetting AudioSettingFromEnvironment() {
  const char* value = std::getenv("RODECOMP_AUDIO");
  if (value == nullptr) {
    return AudioSetting::Default;
  }
  if (std::strcmp(value, "0") == 0 || std::strcmp(value, "off") == 0) {
    return AudioSetting::Off;
  }
  return std::strcmp(value, "null") == 0 ? AudioSetting::Null : AudioSetting::Default;
}

float Dot(const Vector3& a, const Vector3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

Vector3 Cross(const Vector3& a, const Vector3& b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

// Mixes the next `frames` frames of `stream` into `out`. Called with the lock held.
void MixStream(Stream& stream, float* out, ma_uint32 frames, std::vector<float>& scratch) {
  if (scratch.size() < static_cast<std::size_t>(frames) * 2) {
    // Only reached if the device asks for a larger period than at start.
    scratch.resize(static_cast<std::size_t>(frames) * 2);
  }
  const float gain = VolumeToGain(stream.volume);
  ma_uint32 done = 0;
  bool rewound = false;
  while (done < frames) {
    ma_uint64 read = 0;
    ma_decoder_read_pcm_frames(&stream.decoder, scratch.data(), frames - done, &read);
    for (ma_uint64 i = 0; i < read * 2; ++i) {
      out[done * 2 + i] += scratch[i] * gain;
    }
    done += static_cast<ma_uint32>(read);
    if (done == frames) {
      return;
    }
    // End of the file: loop or finish, as Miles does with its loop count.
    // A file that yields nothing right after a rewind would loop forever
    // here, so it ends too.
    if (stream.loopsLeft == 1 || (rewound && read == 0)) {
      stream.status = Status::Done;
      return;
    }
    if (stream.loopsLeft > 1) {
      --stream.loopsLeft;
    }
    if (ma_decoder_seek_to_pcm_frame(&stream.decoder, 0) != MA_SUCCESS) {
      stream.status = Status::Done;
      return;
    }
    rewound = true;
  }
}

void DataCallback(ma_device* device, void* output, const void*, ma_uint32 frames) {
  auto* state = static_cast<Mixer::State*>(device->pUserData);
  auto* out = static_cast<float*>(output);  // pre-silenced by miniaudio
  std::lock_guard lock(state->mutex);
  for (Sample* sample : state->samples) {
    if (sample->status != Status::Playing) {
      continue;
    }
    float left = VolumeToGain(sample->volume);
    float right = left;
    if (sample->positional) {
      float positionalLeft = 0.0f;
      float positionalRight = 0.0f;
      PositionalGains(sample->position, state->listenerForward, state->listenerUp, sample->maximumDistance,
                      sample->minimumDistance, &positionalLeft, &positionalRight);
      left *= positionalLeft;
      right *= positionalRight;
    }
    const std::size_t total = sample->frames.size() / 2;
    const std::size_t count = std::min<std::size_t>(frames, total - sample->cursor);
    const float* source = sample->frames.data() + sample->cursor * 2;
    for (std::size_t i = 0; i < count; ++i) {
      out[i * 2] += source[i * 2] * left;
      out[i * 2 + 1] += source[i * 2 + 1] * right;
    }
    sample->cursor += count;
    if (sample->cursor >= total) {
      sample->status = Status::Done;
    }
  }
  for (Stream* stream : state->streams) {
    if (stream->status == Status::Playing) {
      MixStream(*stream, out, frames, state->scratch);
    }
  }
}

}  // namespace

float VolumeToGain(int volume) { return static_cast<float>(std::clamp(volume, 0, 127)) / 127.0f; }

void PositionalGains(const Vector3& position, const Vector3& forward, const Vector3& up, float maximum, float minimum,
                     float* left, float* right) {
  const float distance = std::sqrt(Dot(position, position));
  if (distance >= maximum) {
    *left = 0.0f;
    *right = 0.0f;
    return;
  }
  const float attenuation = distance <= minimum || distance <= 0.0f ? 1.0f : minimum / distance;
  // Miles follows DirectSound 3D: a left-handed space in which the listener's
  // right is up x forward.
  float side = 0.0f;
  Vector3 rightAxis = Cross(up, forward);
  const float rightLength = std::sqrt(Dot(rightAxis, rightAxis));
  if (distance > 1e-4f && rightLength > 1e-6f) {
    side = Dot(position, rightAxis) / (distance * rightLength);
  }
  side = std::clamp(side, -1.0f, 1.0f);
  // Balance law: centred sounds keep full volume on both sides; a sound fully
  // to one side is silent on the other.
  *left = attenuation * std::min(1.0f, 1.0f - side);
  *right = attenuation * std::min(1.0f, 1.0f + side);
}

Mixer& Mixer::Instance() {
  // Leaked on purpose: the client's atexit handler (AIL_shutdown) and its
  // global destructors may run after port statics are destroyed.
  static Mixer* mixer = new Mixer();
  return *mixer;
}

Mixer::Mixer() : m_state(new State()) {}

Mixer::~Mixer() {
  Close();
  delete m_state;
}

bool Mixer::Open(unsigned requestedRate, int requestedBits, int requestedChannels) {
  State& state = *m_state;
  if (state.open) {
    return true;
  }
  state.open = true;
  state.deviceRunning = false;
  const AudioSetting setting = AudioSettingFromEnvironment();
  if (setting == AudioSetting::Off) {
    PORT_LOG_INFO("Audio: disabled by RODECOMP_AUDIO, sounds are silent");
    return true;
  }
  ma_context* context = nullptr;
  if (setting == AudioSetting::Null) {
    const ma_backend backends[] = {ma_backend_null};
    if (ma_context_init(backends, 1, nullptr, &state.context) == MA_SUCCESS) {
      state.ownContext = true;
      context = &state.context;
    }
  }
  ma_device_config config = ma_device_config_init(ma_device_type_playback);
  config.playback.format = ma_format_f32;
  config.playback.channels = 2;
  config.sampleRate = 0;  // the device's native rate
  config.dataCallback = &DataCallback;
  config.pUserData = m_state;
  if (ma_device_init(context, &config, &state.device) != MA_SUCCESS) {
    PORT_LOG_WARN("Audio: no output device could be opened, sounds are silent");
    ReleaseContext();
    return true;
  }
  state.rate = state.device.sampleRate;
  // Large enough for any period the device asks for; MixStream grows it if not.
  state.scratch.resize(static_cast<std::size_t>(std::max<ma_uint32>(state.device.playback.internalPeriodSizeInFrames, 4096)) * 2 * 4);
  if (ma_device_start(&state.device) != MA_SUCCESS) {
    PORT_LOG_WARN("Audio: the output device could not be started, sounds are silent");
    ma_device_uninit(&state.device);
    ReleaseContext();
    return true;
  }
  state.deviceRunning = true;
  PORT_LOG_INFO("Audio: %s on %s, %u Hz stereo (the client asked for %u Hz, %d bit, %d channel(s))", state.device.playback.name,
                ma_get_backend_name(state.device.pContext->backend), state.rate, requestedRate, requestedBits, requestedChannels);
  return true;
}

void Mixer::Close() {
  State& state = *m_state;
  if (!state.open) {
    return;
  }
  if (state.deviceRunning) {
    ma_device_uninit(&state.device);  // stops the callback
    state.deviceRunning = false;
  }
  ReleaseContext();
  std::vector<Sample*> samples;
  std::vector<Stream*> streams;
  {
    std::lock_guard lock(state.mutex);
    samples.swap(state.samples);
    streams.swap(state.streams);
    state.open = false;
  }
  if (!samples.empty() || !streams.empty()) {
    PORT_LOG_DEBUG("Audio: closing with %zu sample(s) and %zu stream(s) still allocated", samples.size(), streams.size());
  }
  for (Sample* sample : samples) {
    delete sample;
  }
  for (Stream* stream : streams) {
    ma_decoder_uninit(&stream->decoder);
    delete stream;
  }
}

void Mixer::ReleaseContext() {
  if (m_state->ownContext) {
    ma_context_uninit(&m_state->context);
    m_state->ownContext = false;
  }
}

bool Mixer::IsOpen() const { return m_state->open; }

bool Mixer::IsSilent() const { return !m_state->deviceRunning; }

std::uint32_t Mixer::DeviceRate() const { return m_state->rate; }

Sample* Mixer::AllocateSample(bool positional) {
  auto* sample = new Sample();
  sample->positional = positional;
  std::lock_guard lock(m_state->mutex);
  m_state->samples.push_back(sample);
  return sample;
}

void Mixer::ReleaseSample(Sample* sample) {
  if (sample == nullptr) {
    return;
  }
  {
    std::lock_guard lock(m_state->mutex);
    auto& samples = m_state->samples;
    const auto it = std::find(samples.begin(), samples.end(), sample);
    if (it == samples.end()) {
      return;  // not ours (or already released)
    }
    samples.erase(it);
  }
  delete sample;
}

void Mixer::ResetSample(Sample* sample) {
  if (sample == nullptr) {
    return;
  }
  std::vector<float> old;
  {
    std::lock_guard lock(m_state->mutex);
    sample->status = Status::Done;
    sample->cursor = 0;
    old.swap(sample->frames);
  }
}

bool Mixer::SetSampleWave(Sample* sample, const void* image) {
  if (sample == nullptr || image == nullptr) {
    return false;
  }
  // Decoded outside the lock: the audio thread keeps mixing meanwhile.
  std::vector<float> frames;
  if (!DecodeToFloatStereo(image, SIZE_MAX, m_state->rate, &frames)) {
    PORT_LOG_DEBUG("Audio: cannot decode a sound (not a supported WAV image)");
    return false;
  }
  {
    std::lock_guard lock(m_state->mutex);
    sample->status = Status::Done;
    sample->cursor = 0;
    sample->frames.swap(frames);
  }
  return true;
}

void Mixer::SetSampleVolume(Sample* sample, int volume) {
  if (sample != nullptr) {
    std::lock_guard lock(m_state->mutex);
    sample->volume = std::clamp(volume, 0, 127);
  }
}

void Mixer::SetSamplePosition(Sample* sample, const Vector3& position) {
  if (sample != nullptr) {
    std::lock_guard lock(m_state->mutex);
    sample->position = position;
  }
}

void Mixer::SetSampleDistances(Sample* sample, float maximum, float minimum) {
  if (sample != nullptr) {
    std::lock_guard lock(m_state->mutex);
    sample->maximumDistance = maximum;
    sample->minimumDistance = minimum;
  }
}

void Mixer::StartSample(Sample* sample) {
  if (sample == nullptr) {
    return;
  }
  std::lock_guard lock(m_state->mutex);
  sample->cursor = 0;
  // Without a device nothing would ever finish the sound: report it done.
  sample->status = m_state->deviceRunning && !sample->frames.empty() ? Status::Playing : Status::Done;
}

void Mixer::EndSample(Sample* sample) {
  if (sample != nullptr) {
    std::lock_guard lock(m_state->mutex);
    sample->status = Status::Done;
  }
}

Status Mixer::SampleStatus(Sample* sample) {
  if (sample == nullptr) {
    return Status::Free;
  }
  std::lock_guard lock(m_state->mutex);
  return sample->status;
}

void Mixer::SetListenerOrientation(const Vector3& forward, const Vector3& up) {
  std::lock_guard lock(m_state->mutex);
  m_state->listenerForward = forward;
  m_state->listenerUp = up;
}

Stream* Mixer::OpenStream(const char* path) {
  if (path == nullptr || *path == '\0') {
    return nullptr;
  }
  auto stream = std::make_unique<Stream>();
  // Decoded as the device consumes it, converted to the device's format.
  // ma_decoder_init_file reaches the file through fopen, which the port
  // translates on Linux (backslashes, case; compat/linux/impl/HostPathInterpose.c).
  ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 2, m_state->rate);
  if (ma_decoder_init_file(path, &config, &stream->decoder) != MA_SUCCESS) {
    PORT_LOG_WARN("Audio: cannot open stream %s", path);
    return nullptr;
  }
  PORT_LOG_DEBUG("Audio: stream %s opened", path);
  Stream* raw = stream.release();
  std::lock_guard lock(m_state->mutex);
  m_state->streams.push_back(raw);
  return raw;
}

void Mixer::CloseStream(Stream* stream) {
  if (stream == nullptr) {
    return;
  }
  {
    std::lock_guard lock(m_state->mutex);
    auto& streams = m_state->streams;
    const auto it = std::find(streams.begin(), streams.end(), stream);
    if (it == streams.end()) {
      return;
    }
    streams.erase(it);
  }
  ma_decoder_uninit(&stream->decoder);
  delete stream;
}

void Mixer::StartStream(Stream* stream) {
  if (stream == nullptr) {
    return;
  }
  std::lock_guard lock(m_state->mutex);
  ma_decoder_seek_to_pcm_frame(&stream->decoder, 0);
  stream->started = true;
  stream->loopsLeft = stream->loopCount;
  if (m_state->deviceRunning) {
    stream->status = Status::Playing;
  } else {
    // Silent: a finite stream is over at once, an endless one plays forever.
    stream->status = stream->loopCount == 0 ? Status::Playing : Status::Done;
  }
}

void Mixer::PauseStream(Stream* stream, bool paused) {
  if (stream == nullptr) {
    return;
  }
  std::lock_guard lock(m_state->mutex);
  if (paused && stream->status == Status::Playing) {
    stream->status = Status::Stopped;
  } else if (!paused && stream->status == Status::Stopped) {
    stream->status = Status::Playing;
  }
}

void Mixer::SetStreamLoopCount(Stream* stream, int count) {
  if (stream != nullptr) {
    std::lock_guard lock(m_state->mutex);
    stream->loopCount = std::max(count, 0);
    stream->loopsLeft = stream->loopCount;
  }
}

void Mixer::SetStreamVolume(Stream* stream, int volume) {
  if (stream != nullptr) {
    std::lock_guard lock(m_state->mutex);
    stream->volume = std::clamp(volume, 0, 127);
  }
}

int Mixer::StreamVolume(Stream* stream) {
  if (stream == nullptr) {
    return 0;
  }
  std::lock_guard lock(m_state->mutex);
  return stream->volume;
}

Status Mixer::StreamStatus(Stream* stream) {
  if (stream == nullptr) {
    return Status::Free;
  }
  std::lock_guard lock(m_state->mutex);
  return stream->status;
}

}  // namespace port::audio
