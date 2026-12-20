#include <cstdio>
#include <cstring>

#include "v71/version.hpp"

// Smoke test: proves the build and test pipeline works.
int main() {
  const char* v = v71::version();
  if (v == nullptr || std::strlen(v) == 0) {
    std::fprintf(stderr, "version() returned an empty string\n");
    return 1;
  }
  std::printf("v71 core version %s\n", v);
  return 0;
}
