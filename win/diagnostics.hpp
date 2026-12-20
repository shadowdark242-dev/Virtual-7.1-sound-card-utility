#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <windows.h>

namespace desktop {
// Single producer (UI) and a low priority disk worker. Never called from audio.
class Diagnostics {
  std::filesystem::path current, previous;
  bool enabled = true;
  std::array<std::string, 256> queue;
  std::atomic<unsigned> next{0}, done{0};
  std::atomic<bool> closing{false};
  unsigned missed = 0;
  HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  std::jthread worker;

public:
  std::atomic<bool> failed{false};
  ~Diagnostics() {
    close();
    if (wake)
      CloseHandle(wake);
  }
  void close() {
    closing = true;
    SetEvent(wake);
    if (worker.joinable())
      worker.join();
  }
  void open(const std::filesystem::path &home, bool enable = true) {
    auto dir = home / L"logs";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    current = dir / L"Virtual71.log";
    previous = dir / L"Virtual71.previous.log";
    enabled = enable;
    if (!wake) {
      failed = true;
      return;
    }
    worker = std::jthread([this] {
      SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
      for (;;) {
        auto index = done.load();
        if (index == next.load()) {
          if (closing && index == next.load())
            break;
          WaitForSingleObject(wake, INFINITE);
          continue;
        }
        // Coalesce bursts into one disk write per 200 ms.
        if (!closing)
          Sleep(200);
        const unsigned until = next.load();
        std::string batch;
        while (index != until) {
          batch += queue[index % queue.size()];
          ++index;
        }
        done = index;
        if (!append(batch))
          failed = true;
      }
    });
  }
  void enable(bool state) { enabled = state; }
  void write(std::string line) {
    if (!enabled || closing || !wake)
      return;
    unsigned index = next.load();
    if (index - done.load() >= queue.size()) {
      ++missed;
      return;
    }
    if (missed) {
      line += " [skipped " + std::to_string(missed) + " events]";
      missed = 0;
    }
    if (line.size() > 2048)
      line.resize(2048);
    queue[index % queue.size()] = format(std::move(line));
    next = index + 1;
    if (index == done.load())
      SetEvent(wake);
  }

private:
  std::string format(std::string line) {
    SYSTEMTIME time{};
    GetLocalTime(&time);
    char stamp[64]{};
    std::snprintf(stamp, sizeof stamp, "%04u-%02u-%02u %02u:%02u:%02u.%03u ",
                  time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute,
                  time.wSecond, time.wMilliseconds);
    if (line.size() > 2048)
      line.resize(2048);
    std::replace_if(
        line.begin(), line.end(), [](char c) { return c == '\r' || c == '\n'; },
        ' ');
    return stamp + line + "\r\n";
  }
  bool append(const std::string &batch) {
    std::error_code ec;
    auto size = std::filesystem::file_size(current, ec);
    if (!ec && size + batch.size() > 2 * 1024 * 1024) {
      if (!MoveFileExW(current.c_str(), previous.c_str(),
                       MOVEFILE_REPLACE_EXISTING))
        return false;
    }
    std::ofstream file(current, std::ios::app | std::ios::binary);
    file << batch;
    file.close();
    return bool(file);
  }
};
} // namespace desktop
