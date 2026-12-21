add_library(v71_core STATIC
  src/version.cpp
  src/resample.cpp
  src/audio.cpp
  src/hrir.cpp
)
target_include_directories(v71_core PUBLIC include)
