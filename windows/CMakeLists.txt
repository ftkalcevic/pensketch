# Windows platform layer: Win32 window, pointer input, Direct2D drawing.
# Everything that knows about Windows lives here; the app logic is in core/.
add_executable(pensketch WIN32
  src/main.cpp
  src/main_window.cpp
  src/main_window.h
  src/pointer_input.cpp
  src/pointer_input.h
  src/d2d_canvas.cpp
  src/d2d_canvas.h
  src/display_metrics.cpp
  src/display_metrics.h
  src/screen_size_dialog.cpp
  src/screen_size_dialog.h
  pensketch.manifest
)
target_link_libraries(pensketch PRIVATE pensketch_core d2d1 dwrite comdlg32 user32 gdi32 ole32 setupapi advapi32 shell32)
target_compile_definitions(pensketch PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
                                              _WIN32_WINNT=0x0A00 WINVER=0x0A00)
if(MSVC)
  # The manifest declares per-monitor DPI awareness (v2).
  set_target_properties(pensketch PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
endif()
if(MINGW)
  # Only used for compile checks on Linux; wWinMain needs -municode there.
  target_link_options(pensketch PRIVATE -municode)
endif()
