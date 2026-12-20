cmake_minimum_required(VERSION 3.16)

project(virtual71 VERSION 0.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(V71_SANITIZE "Build with address and undefined behaviour sanitizers" OFF)
if(V71_SANITIZE AND NOT MSVC)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

if(MSVC)
  add_compile_options(/W4 /permissive-)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_subdirectory(core)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

# The Windows layer (WASAPI, tray UI, installer) is added in stage 1.
