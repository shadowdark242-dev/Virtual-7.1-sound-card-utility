#include "engine.hpp"
#include "test_sample.hpp"
#include "v71/resample.hpp"
#include <algorithm>
#include <audioclient.h>
#include <avrt.h>
#include <cmath>
#include <fstream>
#include <functiondiscoverykeys_devpkey.h>
#include <immintrin.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <windows.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
using namespace v71;
namespace desktop {
namespace {
void check(HRESULT hr) {
  if (FAILED(hr))
    throw hr;
}
ComPtr<IMMDeviceEnumerator> enumerator() {
  ComPtr<IMMDeviceEnumerator> e;
  check(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                         IID_PPV_ARGS(&e)));
  return e;
}
template <class T> struct TaskMem {
  T *ptr = nullptr;
  ~TaskMem() { CoTaskMemFree(ptr); }
};
struct Event {
  HANDLE handle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  ~Event() {
    if (handle)
      CloseHandle(handle);
  }
};
struct Stream {
  ComPtr<IAudioClient> client;
  Event event;
  UINT32 capacity = 0;
  int n = 0;
  DWORD mask = 0;
  REFERENCE_TIME latency = 0;
  void open(const std::wstring &id, bool input) {
    ComPtr<IMMDevice> dev;
    bool loop = input && id.starts_with(L"loop:");
    check(enumerator()->GetDevice(id.c_str() + (loop ? 5 : 0), &dev));
    check(dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client));
    TaskMem<WAVEFORMATEX> mix;
    check(client->GetMixFormat(&mix.ptr));
    n = input ? mix.ptr->nChannels : 2;
    if (n < 1 || n > 8)
      throw HRESULT(AUDCLNT_E_UNSUPPORTED_FORMAT);
    WAVEFORMATEXTENSIBLE fmt{};
    fmt.Format = {WAVE_FORMAT_EXTENSIBLE,
                  WORD(n),
                  rate,
                  DWORD(rate * n * 4),
                  WORD(n * 4),
                  32,
                  22};
    fmt.Samples.wValidBitsPerSample = 32;
    fmt.SubFormat = KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
    mask = n == 8 ? 0x63f : n == 6 ? 0x60f : n == 1 ? 4 : 3;
    if (input && mix.ptr->wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
        mix.ptr->cbSize >= 22) {
      auto native =
          reinterpret_cast<WAVEFORMATEXTENSIBLE *>(mix.ptr)->dwChannelMask;
      if (native)
        mask = native;
    }
    fmt.dwChannelMask = mask;
    check(client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                             (loop ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0) |
                                 AUDCLNT_STREAMFLAGS_EVENTCALLBACK |
                                 AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                                 AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
                             0, 0, &fmt.Format, nullptr));
    check(client->SetEventHandle(event.handle));
    check(client->GetBufferSize(&capacity));
    client->GetStreamLatency(&latency);
  }
  ~Stream() {
    if (client)
      client->Stop();
  }
};
struct Priority {
  DWORD task = 0;
  HANDLE handle = AvSetMmThreadCharacteristicsW(L"Pro Audio", &task);
  ~Priority() {
    if (handle)
      AvRevertMmThreadCharacteristics(handle);
  }
};
} // namespace
std::vector<Endpoint> devices(bool capture) {
  std::vector<Endpoint> out;
  ComPtr<IMMDeviceCollection> list;
  check(enumerator()->EnumAudioEndpoints(capture ? eCapture : eRender,
                                         DEVICE_STATE_ACTIVE, &list));
  UINT n = 0;
  check(list->GetCount(&n));
  for (UINT i = 0; i < n; ++i) {
    ComPtr<IMMDevice> d;
    ComPtr<IPropertyStore> store;
    TaskMem<wchar_t> id;
    if (FAILED(list->Item(i, &d)) || FAILED(d->GetId(&id.ptr)) ||
        FAILED(d->OpenPropertyStore(STGM_READ, &store)))
      continue;
    PROPVARIANT value{};
    if (FAILED(store->GetValue(PKEY_Device_FriendlyName, &value)))
      continue;
    Endpoint ep{id.ptr, value.vt == VT_LPWSTR ? value.pwszVal : id.ptr, 0, 0,
                0};
    PropVariantClear(&value);
    if (SUCCEEDED(store->GetValue(PKEY_AudioEngine_DeviceFormat, &value))) {
      if (value.vt == VT_BLOB && value.blob.cbSize >= sizeof(WAVEFORMATEX)) {
        auto *fmt = reinterpret_cast<WAVEFORMATEX *>(value.blob.pBlobData);
        ep.channels = fmt->nChannels;
        ep.hz = fmt->nSamplesPerSec;
        ep.bits = fmt->wBitsPerSample;
        if (fmt->wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
            value.blob.cbSize >= sizeof(WAVEFORMATEXTENSIBLE))
          ep.bits = reinterpret_cast<WAVEFORMATEXTENSIBLE *>(fmt)
                        ->Samples.wValidBitsPerSample;
      }
      PropVariantClear(&value);
    }
    out.push_back(ep);
  }
  return out;
}
// Optional Windows endpoint format configuration. IPolicyConfig is not a
// supported public SDK interface. Never use it for non-cable devices.
std::wstring defaultOutput() noexcept {
  try {
    ComPtr<IMMDevice> device;
    if (FAILED(
            enumerator()->GetDefaultAudioEndpoint(eRender, eConsole, &device)))
      return {};
    TaskMem<wchar_t> id;
    if (FAILED(device->GetId(&id.ptr)))
      return {};
    return id.ptr;
  } catch (...) {
    return {};
  }
}
long configureCable() {
  struct Policy : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat(PCWSTR, WAVEFORMATEX **) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(PCWSTR, int,
                                                      WAVEFORMATEX **) = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat(PCWSTR) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(PCWSTR, WAVEFORMATEX *,
                                                      WAVEFORMATEX *) = 0;
  };
  constexpr GUID cls = {0x870af99c,
                        0x171d,
                        0x4f9e,
                        {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};
  constexpr GUID iid = {0xf8679f50,
                        0x850a,
                        0x41cf,
                        {0x9c, 0x72, 0x43, 0x0f, 0x29, 0x02, 0x90, 0xc8}};
  for (auto &ep : devices(false)) {
    if (ep.name.find(L"CABLE Input") == ep.name.npos ||
        ep.name.find(L"VB-Audio Virtual Cable") == ep.name.npos)
      continue;
    if (ep.channels == 8 && ep.bits == 24 && ep.hz == rate)
      return S_FALSE;
    ComPtr<Policy> policy;
    HRESULT hr = CoCreateInstance(cls, nullptr, CLSCTX_ALL, iid, &policy);
    if (FAILED(hr))
      return hr;
    WAVEFORMATEXTENSIBLE fmt{};
    fmt.Format = {WAVE_FORMAT_EXTENSIBLE, 8, rate, rate * 24, 24, 24, 22};
    fmt.Samples.wValidBitsPerSample = 24;
    fmt.SubFormat = KSDATAFORMAT_SUBTYPE_PCM;
    fmt.dwChannelMask = 0x63f;
    hr = policy->SetDeviceFormat(ep.id.c_str(), &fmt.Format, nullptr);
    if (FAILED(hr))
      return hr;
    for (auto &current : devices(false))
      if (current.id == ep.id && current.channels == 8 && current.bits == 24 &&
          current.hz == rate)
        return S_OK;
    return E_FAIL;
  }
  return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}
void Engine::stop() {
  if (worker.joinable()) {
    worker.request_stop();
    worker.join();
  }
  channels = 0;
  cpu = 0;
  latency = 0;
  error = 0;
  drops = 0;
  phase = "idle";
  gaps = 0;
  overruns = 0;
  testState = 0;
  detected = 0;
  sampleAvailable = false;
  for (auto &p : peaks)
    p = 0;
}
static std::unique_ptr<Processor> prepare(const Route &r) {
  if (r.microphone)
    return std::make_unique<Processor>(Filters{}, true);
  if (r.profile.empty())
    return std::make_unique<Processor>(studio());
  if (std::filesystem::file_size(r.profile) > 8 * 1024 * 1024)
    throw HRESULT(E_INVALIDARG);
  std::ifstream wav(r.profile, std::ios::binary);
  std::vector<unsigned char> bytes(std::istreambuf_iterator<char>(wav), {});
  return std::make_unique<Processor>(read_hrir(bytes));
}
void Engine::update(Route next, Controls p) {
  if (worker.joinable() && route.input == next.input &&
      route.output == next.output && !error && route.profile != next.profile) {
    // Allocate and reclaim filters on the control side. The worker only
    // swaps indices after completing its previous crossfade.
    processors[producer] = prepare(next);
    producer = prepared.exchange(producer | 4) & 3;
    route.profile = next.profile;
  }
  if (worker.joinable() && route == next && !error) {
    slots[writer] = p;
    writer = middle.exchange(writer | 4) & 3;
    return;
  }
  stop();
  route = next;
  middle = 1;
  writer = 0;
  producer = 0;
  prepared = 1;
  worker = std::jthread([this, next, p](std::stop_token token) {
    HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    try {
      check(init);
      stream(next, p, token);
    } catch (HRESULT hr) {
      error = hr;
    } catch (...) {
      error = E_INVALIDARG;
    }
    channels = 0;
    if (SUCCEEDED(init))
      CoUninitialize();
  });
}
void Engine::stream(Route r, Controls p, std::stop_token stopToken) {
  _mm_setcsr(_mm_getcsr() | 0x8040);
  phase = "prepare HRIR";
  int active = 2;
  processors[active] = prepare(r);
  const auto testFrames =
      r.microphone ? std::vector<Frame>{} : makeChannelTest(r.testSample);
  sampleAvailable = !testFrames.empty();
  size_t testCursor = 0;
  std::unique_ptr<Processor> fading;
  int fade = 0;
  Stream input, output, clock;
  ComPtr<IAudioRenderClient> silence;
  bool loop = r.input.starts_with(L"loop:");
  if (loop) {
    if (r.input.substr(5) == r.output)
      throw HRESULT(E_INVALIDARG);
    // A silent client keeps loopback events flowing while the source is idle.
    phase = "open loopback clock";
    clock.open(r.input.substr(5), false);
    check(clock.client->GetService(IID_PPV_ARGS(&silence)));
  }
  phase = "open capture";
  input.open(r.input, true);
  phase = "open render";
  output.open(r.output, false);
  phase = "initialize services";
  ComPtr<IAudioCaptureClient> capture;
  ComPtr<IAudioRenderClient> render;
  check(input.client->GetService(IID_PPV_ARGS(&capture)));
  check(output.client->GetService(IID_PPV_ARGS(&render)));
  std::array<Frame, block> chunk{};
  std::array<Stereo, block> result{};
  // Capture and render run on different clocks. The resampler absorbs the
  // difference so the queue neither grows nor runs dry over time.
  Resampler fifo(1 << 15);
  // One full device buffer plus one period and one DSP block.
  const double margin = double(output.capacity + rate / 100 + block);
  DriftController drift(margin);
  std::vector<Stereo> scratch(output.capacity);
  const auto map = channel_map(input.mask, input.n);
  unsigned filled = 0;
  LARGE_INTEGER lastRender{};
  bool started = false;
  int reader = 2;
  auto configure = [&] {
    auto config = p;
    if (!config.format) {
      config.format = input.n;
      config.automatic = input.n > 2;
    }
    processors[active]->set(config);
  };
  configure();
  HANDLE events[]{input.event.handle, output.event.handle, clock.event.handle};
  LARGE_INTEGER freq{}, begin{}, end{};
  QueryPerformanceFrequency(&freq);
  Priority priority;
  phase = "start capture";
  check(input.client->Start());
  if (loop)
    check(clock.client->Start());
  channels = input.n;
  int consecutiveTimeouts = 0;
  while (!stopToken.stop_requested()) {
    DWORD event = WaitForMultipleObjects(loop ? 3 : 2, events, FALSE, 50);
    if (event == WAIT_TIMEOUT) {
      if (++consecutiveTimeouts > 40) {
        UINT32 padding = 0;
        check(input.client->GetCurrentPadding(&padding));
        consecutiveTimeouts = 0;
        for (auto &peak : peaks)
          peak = 0;
      }
      continue;
    }
    consecutiveTimeouts = 0;
    if (event == WAIT_FAILED)
      throw HRESULT(E_FAIL);
    if (event == WAIT_OBJECT_0 + 2) {
      UINT32 padding = 0;
      check(clock.client->GetCurrentPadding(&padding));
      if (padding < clock.capacity) {
        BYTE *data = nullptr;
        check(silence->GetBuffer(clock.capacity - padding, &data));
        check(silence->ReleaseBuffer(clock.capacity - padding,
                                     AUDCLNT_BUFFERFLAGS_SILENT));
      }
    }
    phase = "capture packets";
    UINT32 packet = 0;
    check(capture->GetNextPacketSize(&packet));
    while (packet) {
      BYTE *raw = nullptr;
      DWORD flags = 0;
      check(capture->GetBuffer(&raw, &packet, &flags, nullptr, nullptr));
      if (started && (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)) {
        ++gaps;
        ++drops;
      }
      auto samples = reinterpret_cast<const float *>(raw);
      for (UINT32 j = 0; j < packet; ++j) {
        auto &frame = chunk[filled];
        frame = {};
        if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT)) {
          for (int c = 0; c < input.n; ++c) {
            int dst = map[c];
            if (dst < 0)
              continue;
            auto x = samples[j * input.n + c];
            frame[dst] = std::isfinite(x) ? std::clamp(x, -8.f, 8.f) : 0;
          }
          if (input.n == 1)
            frame[1] = frame[0];
        }
        if (++filled != block)
          continue;
        filled = 0;
        if (middle.load() & 4) {
          reader = middle.exchange(reader) & 3;
          if (slots[reader].test != p.test) {
            testCursor = 0;
            testState = 0;
          }
          p = slots[reader];
          configure();
        }
        if (p.test == 8) {
          if (testFrames.empty())
            testState = 3;
          else if (testCursor < testFrames.size())
            testState = 1;
          for (auto &frame : chunk) {
            frame = testCursor < testFrames.size() ? testFrames[testCursor++]
                                                   : Frame{};
          }
          if (!testFrames.empty() && testCursor == testFrames.size())
            testState = 2;
        }
        QueryPerformanceCounter(&begin);
        if (!fade && (prepared.load() & 4)) {
          // Leave the retired processor in the returned slot. It can
          // be reclaimed by the UI as soon as publication completes.
          fading.swap(processors[active]);
          active = prepared.exchange(active) & 3;
          configure();
          fade = block * 4;
        }
        processors[active]->process(chunk, result);
        if (fade) {
          std::array<Stereo, block> previous;
          fading->process(chunk, previous);
          for (int i = 0; i < block; ++i) {
            float mix = float(--fade) / (block * 4);
            for (int e = 0; e < 2; ++e)
              result[i][e] = std::lerp(result[i][e], previous[i][e], mix);
          }
        }
        QueryPerformanceCounter(&end);
        auto load = int(1000.0 * (end.QuadPart - begin.QuadPart) * rate /
                        freq.QuadPart / block);
        cpu = (cpu.load() * 9 + load) / 10;
        float maxima[10]{};
        if (!r.microphone) {
          const auto &levels = processors[active]->levels();
          std::copy(levels.begin(), levels.end(), maxima);
          detected = processors[active]->detected();
        }
        for (int k = 0; k < block; ++k) {
          if (r.microphone)
            for (int c = 0; c < 2; ++c)
              maxima[c] = std::max(maxima[c], std::abs(chunk[k][c]));
          for (int e = 0; e < 2; ++e)
            maxima[8 + e] = std::max(maxima[8 + e], std::abs(result[k][e]));
        }
        for (int c = 0; c < 10; ++c)
          peaks[c] = std::max(maxima[c], peaks[c].load() * .978f);
        if (!fifo.push(result.data(), block))
          ++drops;
      }
      check(capture->ReleaseBuffer(packet));
      check(capture->GetNextPacketSize(&packet));
    }
    if (!started && fifo.buffered() < rate / 100 + block)
      continue;
    phase = "write render buffer";
    UINT32 padding = 0;
    check(output.client->GetCurrentPadding(&padding));
    const double ratio = drift.ratio();
    if (!padding && started && event == WAIT_OBJECT_0 + 1 &&
        fifo.available(ratio) == 0) {
      ++drops;
      drift.starved();
      // Re-prime one period after starvation to break repeated underruns.
      check(output.client->Stop());
      started = false;
      continue;
    }
    // Hard resynchronisation only if the queue is far beyond the level the
    // drift controller holds (for example after the source stalled).
    const double queued = fifo.buffered() + padding;
    const double ceiling = drift.locked()
                               ? drift.target() + rate / 20
                               : margin + rate / 50;
    if (queued > ceiling) {
      fifo.skip(queued - (drift.locked() ? drift.target() : margin));
      ++drops;
      ++overruns;
    }
    UINT32 frames = UINT32(std::min<std::size_t>(fifo.available(ratio),
                                                 output.capacity - padding));
    if (frames) {
      BYTE *dest = nullptr;
      check(render->GetBuffer(frames, &dest));
      const auto produced = fifo.pull(scratch.data(), frames, ratio);
      auto samples = reinterpret_cast<float *>(dest);
      for (UINT32 i = 0; i < frames; ++i) {
        const auto pair = i < produced ? scratch[i] : Stereo{};
        samples[i * 2] = pair[0];
        samples[i * 2 + 1] = pair[1];
      }
      check(render->ReleaseBuffer(frames, 0));
      if (!started) {
        check(output.client->Start());
        started = true;
        QueryPerformanceCounter(&lastRender);
      }
    }
    if (started) {
      LARGE_INTEGER now{};
      QueryPerformanceCounter(&now);
      const double seconds =
          double(now.QuadPart - lastRender.QuadPart) / double(freq.QuadPart);
      lastRender = now;
      drift.update(fifo.buffered() + padding + frames, seconds);
    }
    latency = int((input.latency + output.latency) / 10000 +
                  (padding + fifo.buffered() + block) * 1000 / rate);
  }
}
} // namespace desktop
