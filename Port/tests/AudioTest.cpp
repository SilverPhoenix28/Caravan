// The port's audio layer (Port/audio): WAV parsing and decoding, the Miles
// file types, positional gains, and the mixer's sample / stream states on
// miniaudio's null backend (no sound is output; sounds take their real time).
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

#include "TestMain.h"
#include "audio/Mixer.h"
#include "audio/WaveFile.h"

namespace audio = port::audio;

namespace {

void Put16(std::vector<std::uint8_t>& out, std::uint16_t value) {
  out.push_back(static_cast<std::uint8_t>(value));
  out.push_back(static_cast<std::uint8_t>(value >> 8));
}

void Put32(std::vector<std::uint8_t>& out, std::uint32_t value) {
  for (int i = 0; i < 4; ++i) {
    out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
  }
}

void PutTag(std::vector<std::uint8_t>& out, const char* tag) { out.insert(out.end(), tag, tag + 4); }

// A mono IMA ADPCM WAV of one 256-byte block (505 samples) that decodes to
// silence: predictor 0, step index 0, all nibbles 0.
std::vector<std::uint8_t> MakeImaAdpcmWave() {
  std::vector<std::uint8_t> fmt;
  Put16(fmt, audio::kFormatImaAdpcm);
  Put16(fmt, 1);       // channels
  Put32(fmt, 22050);   // rate
  Put32(fmt, 11100);   // bytes per second (informative)
  Put16(fmt, 256);     // block align
  Put16(fmt, 4);       // bits per sample
  Put16(fmt, 2);       // extra size
  Put16(fmt, 505);     // samples per block
  std::vector<std::uint8_t> data(256, 0);
  std::vector<std::uint8_t> out;
  PutTag(out, "RIFF");
  Put32(out, static_cast<std::uint32_t>(4 + 8 + fmt.size() + 8 + data.size()));
  PutTag(out, "WAVE");
  PutTag(out, "fmt ");
  Put32(out, static_cast<std::uint32_t>(fmt.size()));
  out.insert(out.end(), fmt.begin(), fmt.end());
  PutTag(out, "data");
  Put32(out, static_cast<std::uint32_t>(data.size()));
  out.insert(out.end(), data.begin(), data.end());
  return out;
}

// Polls `done` for up to `timeout`.
template <typename Predicate>
bool WaitFor(Predicate done, std::chrono::milliseconds timeout) {
  const auto end = std::chrono::steady_clock::now() + timeout;
  while (std::chrono::steady_clock::now() < end) {
    if (done()) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return done();
}

bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

void TestWaveFiles() {
  // PCM image round trip.
  const std::vector<std::int16_t> pcm = {0, 1000, -1000, 32767, -32768, 5, 6, 7};
  const std::vector<std::uint8_t> image = audio::MakePcm16Wave(pcm.data(), pcm.size(), 2, 11025);
  audio::WaveInfo info;
  PORT_CHECK(audio::ParseWave(image.data(), image.size(), &info));
  PORT_CHECK(info.formatTag == audio::kFormatPcm && info.channels == 2 && info.rate == 11025 && info.bits == 16);
  PORT_CHECK(info.dataSize == pcm.size() * 2 && info.imageSize == image.size());
  PORT_CHECK(audio::DetectFileType(image.data(), static_cast<std::size_t>(image.size())) == audio::FileType::PcmWav);
  std::vector<std::int16_t> decoded;
  std::uint32_t channels = 0;
  std::uint32_t rate = 0;
  PORT_CHECK(audio::DecodeToPcm16(image.data(), image.size(), &decoded, &channels, &rate));
  PORT_CHECK(decoded == pcm && channels == 2 && rate == 11025);

  // A data chunk claiming more than the file holds is cut to the file.
  std::vector<std::uint8_t> truncated = image;
  truncated.resize(truncated.size() - 4);
  PORT_CHECK(audio::ParseWave(truncated.data(), truncated.size(), &info) && info.dataSize == pcm.size() * 2 - 4);

  // Miles file types.
  const std::uint8_t id3[] = {'I', 'D', '3', 4, 0, 0, 0, 0, 0, 0};
  const std::uint8_t mpegSync[] = {0xFF, 0xFB, 0x90, 0x00};
  const std::uint8_t junk[] = {'O', 'g', 'g', 'S'};
  PORT_CHECK(audio::DetectFileType(id3, sizeof(id3)) == audio::FileType::Mp3);
  PORT_CHECK(audio::DetectFileType(mpegSync, sizeof(mpegSync)) == audio::FileType::Mp3);
  PORT_CHECK(audio::DetectFileType(junk, sizeof(junk)) == audio::FileType::Unknown);

  // IMA ADPCM, as AIL_decompress_ADPCM decodes it.
  const std::vector<std::uint8_t> adpcm = MakeImaAdpcmWave();
  PORT_CHECK(audio::DetectFileType(adpcm.data(), adpcm.size()) == audio::FileType::AdpcmWav);
  PORT_CHECK(audio::DecodeToPcm16(adpcm.data(), adpcm.size(), &decoded, &channels, &rate));
  PORT_CHECK(channels == 1 && rate == 22050 && decoded.size() == 505);

  // Stereo float at another rate, as the mixer plays it.
  std::vector<float> frames;
  PORT_CHECK(audio::DecodeToFloatStereo(adpcm.data(), SIZE_MAX, 44100, &frames));
  PORT_CHECK(frames.size() >= 2 * 1000 && frames.size() <= 2 * 1020);
}

void TestPositionalGains() {
  const audio::Vector3 forward{0.0f, 0.0f, 1.0f};
  const audio::Vector3 up{0.0f, 1.0f, 0.0f};
  float left = 0.0f;
  float right = 0.0f;
  // Within the minimum distance, straight ahead: full volume on both sides.
  audio::PositionalGains({0.0f, 0.0f, 10.0f}, forward, up, 250.0f, 40.0f, &left, &right);
  PORT_CHECK(Near(left, 1.0f) && Near(right, 1.0f));
  // To the right (DirectSound 3D: right = up x forward = +x), attenuated
  // to minimum / distance.
  audio::PositionalGains({100.0f, 0.0f, 0.0f}, forward, up, 250.0f, 40.0f, &left, &right);
  PORT_CHECK(Near(left, 0.0f) && Near(right, 0.4f));
  audio::PositionalGains({-100.0f, 0.0f, 0.0f}, forward, up, 250.0f, 40.0f, &left, &right);
  PORT_CHECK(Near(left, 0.4f) && Near(right, 0.0f));
  // Beyond the maximum distance: silent.
  audio::PositionalGains({0.0f, -250.0f, 0.0f}, forward, up, 250.0f, 40.0f, &left, &right);
  PORT_CHECK(left == 0.0f && right == 0.0f);
  PORT_CHECK(Near(audio::VolumeToGain(127), 1.0f) && audio::VolumeToGain(-5) == 0.0f && Near(audio::VolumeToGain(200), 1.0f));
}

void TestMixer() {
  audio::Mixer& mixer = audio::Mixer::Instance();
  PORT_CHECK(mixer.Open(22050, 16, 2));
  if (mixer.IsSilent()) {
    std::fprintf(stderr, "null backend unavailable, mixer timing checks skipped\n");
    mixer.Close();
    return;
  }

  // 50 ms of silence at 22050 Hz.
  const std::vector<std::int16_t> pcm(22050 / 20, 0);
  const std::vector<std::uint8_t> image = audio::MakePcm16Wave(pcm.data(), pcm.size(), 1, 22050);

  audio::Sample* sample = mixer.AllocateSample(false);
  PORT_CHECK(mixer.SampleStatus(sample) == audio::Status::Done);
  const std::uint8_t notWave[16] = {};
  PORT_CHECK(!mixer.SetSampleWave(sample, notWave));
  PORT_CHECK(mixer.SetSampleWave(sample, image.data()));
  mixer.SetSampleVolume(sample, 100);
  mixer.StartSample(sample);
  PORT_CHECK(mixer.SampleStatus(sample) == audio::Status::Playing);
  PORT_CHECK(WaitFor([&] { return mixer.SampleStatus(sample) == audio::Status::Done; }, std::chrono::seconds(3)));
  // Ended early by the client.
  mixer.StartSample(sample);
  mixer.EndSample(sample);
  PORT_CHECK(mixer.SampleStatus(sample) == audio::Status::Done);
  mixer.ReleaseSample(sample);

  // Positional sample.
  audio::Sample* sample3D = mixer.AllocateSample(true);
  PORT_CHECK(mixer.SetSampleWave(sample3D, image.data()));
  mixer.SetSamplePosition(sample3D, {30.0f, 0.0f, 30.0f});
  mixer.SetSampleDistances(sample3D, 250.0f, 40.0f);
  mixer.StartSample(sample3D);
  PORT_CHECK(WaitFor([&] { return mixer.SampleStatus(sample3D) == audio::Status::Done; }, std::chrono::seconds(3)));
  mixer.ReleaseSample(sample3D);

  // Streams from a file: played twice, then done; paused and resumed.
  const char* path = "port_audio_test.wav";
  if (std::FILE* file = std::fopen(path, "wb")) {
    std::fwrite(image.data(), 1, image.size(), file);
    std::fclose(file);
  }
  PORT_CHECK(mixer.OpenStream("port_audio_test_missing.mp3") == nullptr);
  audio::Stream* stream = mixer.OpenStream(path);
  PORT_CHECK(stream != nullptr);
  if (stream != nullptr) {
    PORT_CHECK(mixer.StreamStatus(stream) == audio::Status::Done);  // not started
    mixer.SetStreamVolume(stream, 90);
    PORT_CHECK(mixer.StreamVolume(stream) == 90);
    mixer.SetStreamLoopCount(stream, 2);
    const auto start = std::chrono::steady_clock::now();
    mixer.StartStream(stream);
    PORT_CHECK(mixer.StreamStatus(stream) == audio::Status::Playing);
    PORT_CHECK(WaitFor([&] { return mixer.StreamStatus(stream) == audio::Status::Done; }, std::chrono::seconds(3)));
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
    PORT_CHECK(elapsed.count() >= 70);  // two plays of 50 ms, with some slack for period granularity

    // Endless loop: still playing after several lengths; pause and resume.
    mixer.SetStreamLoopCount(stream, 0);
    mixer.StartStream(stream);
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    PORT_CHECK(mixer.StreamStatus(stream) == audio::Status::Playing);
    mixer.PauseStream(stream, true);
    PORT_CHECK(mixer.StreamStatus(stream) == audio::Status::Stopped);
    mixer.PauseStream(stream, false);
    PORT_CHECK(mixer.StreamStatus(stream) == audio::Status::Playing);
    mixer.CloseStream(stream);
  }
  std::remove(path);
  mixer.Close();
  PORT_CHECK(!mixer.IsOpen());
}

void TestSilentMixer() {
  // Without a device, sounds are done at once and endless streams play on.
#if defined(_WIN32)
  _putenv_s("RODECOMP_AUDIO", "off");
#else
  setenv("RODECOMP_AUDIO", "off", 1);
#endif
  audio::Mixer& mixer = audio::Mixer::Instance();
  PORT_CHECK(mixer.Open(22050, 16, 2) && mixer.IsSilent());
  const std::vector<std::int16_t> pcm(100, 0);
  const std::vector<std::uint8_t> image = audio::MakePcm16Wave(pcm.data(), pcm.size(), 1, 22050);
  audio::Sample* sample = mixer.AllocateSample(false);
  PORT_CHECK(mixer.SetSampleWave(sample, image.data()));
  mixer.StartSample(sample);
  PORT_CHECK(mixer.SampleStatus(sample) == audio::Status::Done);
  mixer.ReleaseSample(sample);
  mixer.Close();
}

}  // namespace

int main() {
#if defined(_WIN32)
  _putenv_s("RODECOMP_AUDIO", "null");
#else
  setenv("RODECOMP_AUDIO", "null", 1);
#endif
  TestWaveFiles();
  TestPositionalGains();
  TestMixer();
  TestSilentMixer();
  return port::test::Finish();
}
