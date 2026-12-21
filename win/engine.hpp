#pragma once
#include "v71/audio.hpp"
#include <atomic>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>

namespace desktop {
struct Endpoint {
  std::wstring id, name;
  int channels, hz, bits;
};
std::vector<Endpoint> devices(bool capture);
std::wstring defaultOutput() noexcept;
long configureCable();
struct Route {
  std::wstring input, output;
  std::filesystem::path profile;
  bool microphone = false;
  std::filesystem::path testSample;
  bool operator==(const Route &) const = default;
};
class Engine {
  Route route;
  std::array<v71::Controls, 3> slots{};
  std::atomic<int> middle{1};
  int writer = 0;
  std::array<std::unique_ptr<v71::Processor>, 3> processors;
  std::atomic<int> prepared{1};
  int producer = 0;
  std::jthread worker;
  void stream(Route, v71::Controls, std::stop_token);

public:
  std::atomic<long> error{0};
  std::atomic<const char *> phase{"idle"};
  std::atomic<int> channels{0}, drops{0}, latency{0}, cpu{0};
  std::atomic<int> gaps{0}, overruns{0};
  std::atomic<int> testState{0}; // 0 idle, 1 playing, 2 finished, 3 unavailable
  std::atomic<bool> sampleAvailable{false};
  // Layout the Auto format renders: 0 off, 2 stereo bypass, 6 or 8.
  std::atomic<int> detected{0};
  std::array<std::atomic<float>, 10> peaks{};
  void update(Route, v71::Controls);
  void stop();
  ~Engine() { stop(); }
};
} // namespace desktop
