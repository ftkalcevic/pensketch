cmake_minimum_required(VERSION 3.20)
project(PenSketch LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PENSKETCH_BUILD_TESTS "Build the core unit tests" ON)

if(MSVC)
  add_compile_options(/W4 /permissive- /utf-8 /EHsc)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Portable core: no platform headers allowed in here.
add_subdirectory(core)

if(PENSKETCH_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

# Windows platform layer and app.
if(WIN32)
  add_subdirectory(windows)
endif()
