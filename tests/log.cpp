#include "diagnostics.hpp"
#include <iostream>
namespace fs = std::filesystem;
int main() {
  auto base = fs::path("test-log") / std::to_string(GetCurrentProcessId());
  desktop::Diagnostics log;
  log.open(base);
  auto path = base / "logs" / "Virtual71.log";
  std::ofstream(path) << std::string(2097152, 'x');
  log.write("ERROR capture HRESULT=0x88890004");
  log.enable(false);
  log.write("Disabled event");
  log.enable(true);
  log.write("WARN first\nsecond");
  log.close();
  std::ifstream file(path);
  std::string text(std::istreambuf_iterator<char>(file), {});
  if (log.failed || text.find("Disabled") != text.npos ||
      text.find("0x88890004") == text.npos ||
      text.find("WARN first second") == text.npos ||
      !fs::exists(base / "logs" / "Virtual71.previous.log"))
    return 1;
  return 0;
}
