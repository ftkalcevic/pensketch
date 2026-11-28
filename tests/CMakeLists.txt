add_executable(pensketch_tests
  main.cpp
  test_geometry.cpp
  test_stroke.cpp
  test_document.cpp
  test_undo.cpp
  test_pressure.cpp
  test_view_transform.cpp
  test_stroke_geometry.cpp
  test_hit_test.cpp
  test_pen_stats.cpp
  test_ink_controller.cpp
  test_json.cpp
  test_sketch_io.cpp
  test_scene_renderer.cpp
)
target_link_libraries(pensketch_tests PRIVATE pensketch_core)
add_test(NAME pensketch_tests COMMAND pensketch_tests)
