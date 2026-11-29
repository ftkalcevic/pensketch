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
  test_primitive.cpp
  test_fitting.cpp
  test_constraints.cpp
  test_cleanup.cpp
  test_real_strokes.cpp
  test_ribbon.cpp
  test_touch_sizes.cpp
  test_screen_size.cpp
  test_touch_gesture.cpp
  test_continuation.cpp
  test_edit.cpp
  test_spline.cpp
  test_snap.cpp
  test_text.cpp
  test_help.cpp
  test_dimension.cpp
  test_constrain.cpp
  test_mirror.cpp
  test_3d.cpp
  test_sketch3d.cpp
)
target_link_libraries(pensketch_tests PRIVATE pensketch_core)
target_compile_definitions(pensketch_tests PRIVATE PENSKETCH_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data"
                                                   PENSKETCH_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME pensketch_tests COMMAND pensketch_tests)

add_executable(pensketch_fitdump fitdump.cpp)
target_link_libraries(pensketch_fitdump PRIVATE pensketch_core)
