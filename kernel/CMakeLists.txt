# The geometry kernel behind core/include/pensketch/kernel.h. Platform-free
# (no Windows headers). OpenCASCADE is used only when PENSKETCH_WITH_OCCT is
# on and OCCT is found (vcpkg: the vs2022-x64-occt preset; or an installed
# OCCT: -DOpenCASCADE_DIR=<install>/cmake). Otherwise a stub that reports no
# kernel (the simple one in core: extrudes, no booleans), so the app always builds.
add_library(pensketch_kernel STATIC)
target_link_libraries(pensketch_kernel PUBLIC pensketch_core)

set(PENSKETCH_OCCT_FOUND OFF)
if(PENSKETCH_WITH_OCCT)
  find_package(OpenCASCADE CONFIG QUIET)
  if(OpenCASCADE_FOUND)
    set(PENSKETCH_OCCT_FOUND ON)
    set(PENSKETCH_OCCT_FOUND ON PARENT_SCOPE)
    message(STATUS "PenSketch: OpenCASCADE ${OpenCASCADE_VERSION} from ${OpenCASCADE_DIR}")
  else()
    message(WARNING "PenSketch: PENSKETCH_WITH_OCCT is on but OpenCASCADE was not found "
                    "(set OpenCASCADE_DIR, or use the vs2022-x64-occt preset); building without it.")
  endif()
endif()

if(PENSKETCH_OCCT_FOUND)
  target_sources(pensketch_kernel PRIVATE kernel_occt.cpp)
  target_include_directories(pensketch_kernel PRIVATE ${OpenCASCADE_INCLUDE_DIR})
  target_link_libraries(pensketch_kernel PUBLIC TKernel TKMath TKG2d TKG3d TKGeomBase TKBRep TKGeomAlgo
                                                 TKTopAlgo TKPrim TKBO TKBool TKMesh TKShHealing)
  target_compile_definitions(pensketch_kernel PUBLIC PENSKETCH_HAS_OCCT=1)
else()
  target_sources(pensketch_kernel PRIVATE kernel_none.cpp)
endif()
