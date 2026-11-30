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
  src/d3d_scene.cpp
  src/d3d_scene.h
  src/display_metrics.cpp
  src/display_metrics.h
  src/screen_size_dialog.cpp
  src/screen_size_dialog.h
  src/text_input.cpp
  src/list_picker.cpp
  src/number_pad.cpp
  src/number_pad.h
  src/list_picker.h
  src/text_input.h
  src/text_winrt.cpp
  pensketch.manifest
)
target_link_libraries(pensketch PRIVATE pensketch_core pensketch_kernel d2d1 d3d11 dxgi d3dcompiler dwrite comdlg32 user32 gdi32 ole32 setupapi advapi32 shell32 comctl32 windowsapp oleaut32)
target_compile_definitions(pensketch PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
                                              _WIN32_WINNT=0x0A00 WINVER=0x0A00)
# The user guide goes next to the program (Help > User guide opens it).
add_custom_command(TARGET pensketch POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:pensketch>/help
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/docs/help.html $<TARGET_FILE_DIR:pensketch>/help/help.html
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/docs/sketch-format.md $<TARGET_FILE_DIR:pensketch>/help/sketch-format.md
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/docs/images $<TARGET_FILE_DIR:pensketch>/help/images
  VERBATIM)
# OpenCASCADE's DLLs go next to the program.
if(PENSKETCH_OCCT_FOUND)
  add_custom_command(TARGET pensketch POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:pensketch> $<TARGET_FILE_DIR:pensketch>
    COMMAND_EXPAND_LISTS)
endif()
if(MSVC)
  # The manifest declares per-monitor DPI awareness (v2).
  set_target_properties(pensketch PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
endif()
if(MINGW)
  # Only used for compile checks on Linux; wWinMain needs -municode there.
  target_link_options(pensketch PRIVATE -municode)
endif()
