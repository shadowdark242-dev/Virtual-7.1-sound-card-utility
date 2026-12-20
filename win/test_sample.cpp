#include "test_sample.hpp"
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <numbers>
#include <sapi.h>
#include <stb_vorbis.c>
#include <wrl/client.h>

namespace desktop {
std::vector<v71::Frame> loadTestSample(const std::filesystem::path &path) {
  std::error_code ec;
  const auto bytes = std::filesystem::file_size(path, ec);
  if (ec || !bytes || bytes > 16 * 1024 * 1024)
    return {};
  std::ifstream file(path, std::ios::binary);
  std::vector<unsigned char> encoded(std::istreambuf_iterator<char>(file), {});
  int error = 0;
  std::unique_ptr<stb_vorbis, decltype(&stb_vorbis_close)> decoder(
      stb_vorbis_open_memory(encoded.data(), int(encoded.size()), &error,
                             nullptr),
      &stb_vorbis_close);
  if (!decoder)
    return {};
  const auto info = stb_vorbis_get_info(decoder.get());
  if (info.channels != 8 || info.sample_rate != v71::rate)
    return {};
  const auto length = stb_vorbis_stream_length_in_samples(decoder.get());
  if (!length || length > 60 * v71::rate)
    return {};
  constexpr int order[] = {0, 2, 1, 7, 5, 6, 3, 4};
  std::array<float, 8 * 1024> buffer{};
  std::vector<v71::Frame> frames;
  frames.reserve(length);
  float peak = 0;
  while (frames.size() < length) {
    int count = stb_vorbis_get_samples_float_interleaved(
        decoder.get(), 8, buffer.data(), int(buffer.size()));
    if (!count)
      break;
    for (int i = 0; i < count && frames.size() < length; ++i) {
      v71::Frame frame{};
      for (int c = 0; c < 8; ++c) {
        auto value = buffer[i * 8 + order[c]];
        if (!std::isfinite(value))
          return {};
        frame[c] = value;
        peak = std::max(peak, std::abs(value));
      }
      frames.push_back(frame);
    }
  }
  if (frames.empty() || peak < .001f)
    return {};
  // Normalize the test only. Playback still respects the master fader.
  const float gain = .85f / peak;
  for (auto &frame : frames)
    for (auto &sample : frame)
      sample *= gain;
  return frames;
}
namespace {
using Microsoft::WRL::ComPtr;
std::vector<float> speak(ISpVoice *voice, const wchar_t *text) {
  ComPtr<IStream> memory;
  ComPtr<ISpStream> stream;
  WAVEFORMATEX format{WAVE_FORMAT_PCM, 1, 24000, 48000, 2, 16, 0};
  constexpr GUID waveFormatId{0xc31adbae, 0x527f, 0x4ff5,
                              {0xa2, 0x30, 0xf6, 0x2b, 0xb6, 0x1f, 0xf7, 0x0c}};
  if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &memory)) ||
      FAILED(CoCreateInstance(CLSID_SpStream, nullptr, CLSCTX_INPROC_SERVER,
                              IID_PPV_ARGS(&stream))) ||
      FAILED(
          stream->SetBaseStream(memory.Get(), waveFormatId, &format)) ||
      FAILED(voice->SetOutput(stream.Get(), FALSE)) ||
      FAILED(voice->Speak(text, SPF_DEFAULT, nullptr)))
    return {};
  STATSTG info{};
  if (FAILED(memory->Stat(&info, STATFLAG_NONAME)) ||
      info.cbSize.QuadPart < 2 || info.cbSize.QuadPart > 24000 * 2 * 10)
    return {};
  std::vector<int16_t> pcm(size_t(info.cbSize.QuadPart / 2));
  LARGE_INTEGER beginning{};
  ULONG used = 0;
  if (FAILED(memory->Seek(beginning, STREAM_SEEK_SET, nullptr)) ||
      FAILED(memory->Read(pcm.data(), ULONG(pcm.size() * 2), &used)) ||
      used != pcm.size() * 2)
    return {};
  float peak = 1;
  for (auto x : pcm)
    peak = std::max(peak, std::abs(float(x)));
  if (peak < 16)
    return {};
  std::vector<float> audio(pcm.size() * 2);
  for (size_t i = 0; i < pcm.size(); ++i) {
    audio[2 * i] = .75f * pcm[i] / peak;
    audio[2 * i + 1] =
        .75f * (pcm[i] + pcm[std::min(i + 1, pcm.size() - 1)]) / (2 * peak);
  }
  return audio;
}
} // namespace
std::vector<v71::Frame>
makeChannelTest(const std::filesystem::path &reference) {
  ComPtr<ISpVoice> voice;
  if (FAILED(CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_ALL,
                              IID_PPV_ARGS(&voice))))
    return loadTestSample(reference);
  voice->SetRate(-1);
  constexpr int order[] = {0, 1, 2, 6, 7, 4, 5, 3};
  constexpr const wchar_t *labels[] = {
      L"Front left", L"Front right", L"Center",     L"Side left",
      L"Side right", L"Rear left",   L"Rear right", L"Subwoofer"};
  std::vector<v71::Frame> frames;
  for (int i = 0; i < 8; ++i) {
    auto speech = speak(voice.Get(), labels[i]);
    if (speech.empty())
      return loadTestSample(reference);
    int channel = order[i];
    for (float sample : speech) {
      v71::Frame frame{};
      // Announce the subwoofer on center before its low-frequency signal.
      frame[channel == 3 ? 2 : channel] = sample;
      frames.push_back(frame);
    }
    if (channel == 3) {
      frames.resize(frames.size() + v71::rate / 5);
      for (int k = 0; k < v71::rate; k++) {
        v71::Frame frame{};
        float ramp = std::min({1.f, k / 480.f, (v71::rate - k) / 480.f});
        frame[3] = .65f * ramp *
                   std::sin(2 * std::numbers::pi_v<float> * 65 * k / v71::rate);
        frames.push_back(frame);
      }
    }
    frames.resize(frames.size() + v71::rate / 3);
  }
  return frames;
}
} // namespace desktop
