add_library(pensketch_core STATIC
  src/geometry.cpp
  src/stroke.cpp
  src/document.cpp
  src/undo.cpp
  src/pressure.cpp
  src/view_transform.cpp
  src/stroke_geometry.cpp
  src/hit_test.cpp
  src/pen_stats.cpp
  src/ink_controller.cpp
  src/json.cpp
  src/sketch_io.cpp
  src/scene_renderer.cpp
  src/primitive.cpp
  src/fitting.cpp
  src/constraints.cpp
  src/sketch_join.cpp
  src/ribbon.cpp
  src/touch_sizes.cpp
  src/screen_size.cpp
  src/touch_gesture.cpp
  src/continuation.cpp
  src/edit.cpp
  src/edit_shape.cpp
  src/action_bar.cpp
  src/spline.cpp
  src/text.cpp
  src/ink_text.cpp
  src/dimension.cpp
  src/ink_dimension.cpp
  src/ink_constrain.cpp
  src/mirror.cpp
)
target_include_directories(pensketch_core PUBLIC include)
target_compile_features(pensketch_core PUBLIC cxx_std_17)
