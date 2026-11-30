cmake_minimum_required(VERSION 3.21)

# With OpenCASCADE (the normal build, preset vs2022-x64-occt): vcpkg brings
# it. Use VCPKG_ROOT if set, else Visual Studio 2022's own vcpkg.
if(PENSKETCH_WITH_OCCT AND NOT CMAKE_TOOLCHAIN_FILE)
  set(_vcpkg_roots "$ENV{VCPKG_ROOT}")
  file(GLOB _vs_vcpkg "$ENV{ProgramFiles}/Microsoft Visual Studio/2022/*/VC/vcpkg")
  list(APPEND _vcpkg_roots ${_vs_vcpkg})
  foreach(_root IN LISTS _vcpkg_roots)
    if(_root AND EXISTS "${_root}/scripts/buildsystems/vcpkg.cmake")
      set(CMAKE_TOOLCHAIN_FILE "${_root}/scripts/buildsystems/vcpkg.cmake" CACHE FILEPATH "vcpkg")
      break()
    endif()
  endforeach()
endif()

project(PenSketch LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PENSKETCH_BUILD_TESTS "Build the core unit tests" ON)
# The geometry kernel for 3D features (milestone 2). Off: the app builds
# without OpenCASCADE. On: found through vcpkg (preset vs2022-x64-occt) or an
# installed OCCT (-DOpenCASCADE_DIR=<OCCT>/cmake).
option(PENSKETCH_WITH_OCCT "Build with the OpenCASCADE geometry kernel" OFF)

if(MSVC)
  add_compile_options(/W4 /permissive- /utf-8 /EHsc)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Portable core: no platform headers allowed in here.
add_subdirectory(core)
# The geometry kernel behind core's kernel.h (OpenCASCADE, or a stub).
add_subdirectory(kernel)

if(PENSKETCH_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

# Windows platform layer and app.
if(WIN32)
  add_subdirectory(windows)
endif()
