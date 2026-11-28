# PenSketch plan: from pen sketch to Alibre

## Goal

A proof of concept: sketch mechanical designs freely with a pen on Windows 11
(for example a robot joint with its motor, gearbox, bearings and shafts), then
carry the sketch into Alibre Design as real CAD geometry.

The sketching itself must stay simple and free-form. The program should help
show design intent (lines, circles, constraints, dimensions) without getting
in the way. The ink is never forced into shapes: it turns into geometry only
when asked.

The agreement behind this plan is in [discussion.md](discussion.md).

## Devices and the Alibre licence

- **Sketching:** the Lenovo convertible (Windows 11, Windows Ink pen).
- **CAD:** Alibre runs on the desktop. The licence moves between the two
  machines, so the sketch app must not need Alibre.
- **Hand-off:** the sketch is saved as a JSON file on the Lenovo and read on
  the desktop, which builds it in Alibre through the Alibre API.

The Android tablet (S Pen) is set aside for now. The portable core keeps it
possible later.

## Rule for all steps: keep the platform separate

The code is split into three layers so the application can move to another
device later by rewriting only the platform layer.

| Layer | Folder | What it holds | May depend on |
|---|---|---|---|
| Core | `core/` | Portable C++17, no Windows headers. Stroke model, pen event handling, palm rejection, eraser, undo, smoothing and stroke outlines, view transform, JSON format. Later: fitting ink to geometry, constraints, intent cues, 3D. | The standard library only |
| Platform | `windows/` | Win32 window, pointer input turned into neutral `PenEvent`s, Direct2D drawing behind the core's `Canvas` interface, menus and file dialogs. Nothing here knows about geometry. | Core, Win32, Direct2D |
| Alibre bridge | `alibre/` (step 3) | Reads the core's sketch model and makes Alibre API calls. | Core, Alibre API |

Everything in the core has unit tests (`tests/`). The UI is checked by hand.

## Steps

### 1. Sketch app basics (Windows only) - built, waiting for a VS 2022 build and a pen test

A C++ Win32 app with pressure ink, the pen's eraser end, undo and redo, and
saving and loading strokes as JSON. Includes the pen readout (pressure, tilt,
buttons, hover, message and point rates) from the earlier test-bench idea.
Details are in "Step 1 as built" below.

### 2. Ink to geometry on request

Select some strokes, or tap "clean up", and the app fits them to lines, arcs
and circles. It also suggests constraints it can see (horizontal, vertical,
perpendicular, parallel, tangent, concentric, equal length), which can be
accepted or ignored. The raw ink stays underneath, so you can switch back.

### 3. Into Alibre through the API

On the desktop, read the saved sketch JSON and build it in Alibre as real
sketches, the same Alibre API approach used in earlier projects. Build it up
in stages: geometry first, then constraints, then dimensions. Record in
`docs/` what maps cleanly and what doesn't.

### 4. A light layer for intent

A few simple cues that keep sketching free-form:
- Handwritten numbers next to a line become dimensions (Windows handwriting
  recognition, `InkAnalyzer`).
- The barrel button draws construction lines.
- A small mark sets a centre or axis.

These map onto Alibre dimensions and constraints. Whether to add standard
parts (bearings, motors) gets decided after this step.

### 5. 3D from sketches (proposed, not yet agreed)

Start with boxes and cylinders drawn in an isometric view, plus extrude and
revolve gestures on 2D profiles (for example a half-profile against a
centreline, revolved into a shaft). Then try reconstruction by optimisation
if those work well. Like the other geometry work, this lives in the core. The
algorithm survey is in the discussion.

## Step 1 as built

### Layout

```
pensample/
  CMakeLists.txt, CMakePresets.json
  core/       portable library: include/pensketch/*.h, src/*.cpp
  tests/      unit tests for the core (self-contained, no test framework to install)
  windows/    Win32 app: main.cpp, main_window, pointer_input, d2d_canvas
  docs/       findings, and the sketch file format
```

### Core modules

| Module | What it does |
|---|---|
| `geometry` | `Vec2`, `Rect`, point and segment distances, segment intersection |
| `pen_event` | The device-neutral `PenEvent` (position in mm, time, pressure, tilt, eraser, barrel) |
| `stroke`, `document` | Strokes with points (x, y, t, pressure, tilt); the ordered stroke list with ids |
| `undo` | Command stack: draw, erase (restores the original order), clear; tracks unsaved changes |
| `ink_controller` | Turns pen events into edits: drawing, erasing as one undo step, palm rejection, cancel, readout state |
| `pressure` | Pressure curve to width (minimum width and gamma) |
| `stroke_geometry` | Catmull-Rom smoothing, decimation, variable-width outline with round caps |
| `hit_test` | Eraser (a circle swept along a segment) against strokes |
| `view_transform` | Millimetres to screen pixels using the monitor DPI, with zoom and pan |
| `pen_stats` | Messages and points per second over a sliding window |
| `json`, `sketch_io` | A small JSON library and the versioned sketch format (see `docs/sketch-format.md`) |
| `canvas`, `scene_renderer` | The drawing interface the platform implements, and the code that draws a document through it |

Document units are millimetres at true size: at 100% zoom, 10 mm in the
sketch is 10 mm on the screen.

### Windows layer

- A plain Win32 window, per-monitor DPI aware (v2). `EnableMouseInPointer(FALSE)`,
  so pen and touch arrive as `WM_POINTER*` and the mouse keeps its own messages.
- `GetPointerPenInfoHistory` collects every coalesced sample. Positions are
  sub-pixel, from `ptHimetricLocation` mapped through `GetPointerDeviceRects`
  (falling back to the pixel location if they disagree). Times come from
  `PerformanceCount`.
- Pressure (0 to 1024, scaled to 0 to 1), tilt, eraser (`PEN_FLAG_ERASER` or
  `PEN_FLAG_INVERTED`) and barrel (`PEN_FLAG_BARREL`).
- Touch goes to the core, which ignores it while the pen is in range (and by
  default altogether; View > Fingers draw turns it on).
- The mouse draws too, so the app can be tried without a pen. Shift+drag erases.
- Direct2D: an `ID2D1HwndRenderTarget` with immediate present. Committed
  strokes are drawn once into a cached bitmap; each frame copies it and draws
  only the stroke in progress, the eraser cursor and the readout.

### Controls

| Action | Pen | Mouse and keyboard |
|---|---|---|
| Draw | Pen tip | Left drag |
| Erase whole strokes | Eraser end, or eraser button | Shift + left drag |
| Pan | | Right or middle drag, wheel, Shift+wheel |
| Zoom | | Ctrl+wheel; Ctrl+0 resets |
| Undo / redo | | Ctrl+Z / Ctrl+Y |
| Clear | | Ctrl+Del (undoable) |
| Pen width | | `[` and `]` |
| New / open / save / save as | | Ctrl+N / Ctrl+O / Ctrl+S / Ctrl+Shift+S |
| Readout on/off | | F2 |

### Building

With Visual Studio 2022 (needs the "Desktop development with C++" workload,
which includes CMake):

```
cmake --preset vs2022-x64
cmake --build --preset vs2022-x64-debug
ctest --preset vs2022-x64-debug
build\vs2022-x64\windows\Debug\pensketch.exe
```

Or open the `pensample` folder in Visual Studio (File > Open > Folder); it
reads `CMakePresets.json`. To get a `.sln`, run the first command and open
`build\vs2022-x64\PenSketch.sln`.

The core and tests also build on Linux (`cmake --preset linux`), which is how
they were developed and tested.

### Checked so far

- 111 core unit tests pass with GCC 13, including under AddressSanitizer and
  UndefinedBehaviorSanitizer. The core also compiles cleanly with Clang.
- The Windows app compiles and links with the MinGW cross-compiler, with no
  warnings.
- Still to do: build with Visual Studio 2022, run the tests on Windows, and try
  the app with the pen on the Lenovo. Record pressure range, tilt, report rates
  and quirks in `docs/`.

### Left for later steps

- Lower latency: a flip-model swap chain with a waitable object, front-buffer
  style drawing and prediction. Measure first by filming the screen in slow motion.
- Partial erasing (cutting strokes), selection and moving strokes.
- Touch gestures for pan and zoom.

## Pen facts (from the earlier research)

| | Lenovo pen on Windows 11 |
|---|---|
| Pressure | 1024 to 4096 levels depending on the pen; the API gives 0 to 1024 |
| Tilt | Usually (Lenovo Pen 2 and newer) |
| Hover | Yes |
| Buttons | A barrel button, often an eraser end |
| Palm rejection | Windows ignores touch while the pen is near; the core also does |
| Report rate | Expect roughly 133 to 240 Hz; the readout measures it |

## Options set aside

- Android (S Pen, Kotlin with Jetpack): paused. The earlier notes on
  `androidx.ink`, front-buffered rendering and motion prediction still apply.
- UWP `InkCanvas` and WPF `InkCanvas`: more built in, but not the C++ Win32
  path chosen, and harder to keep separate from the app logic.
- Cross-platform UI toolkits (Qt, Flutter, web): set aside in favour of native
  Win32 with a portable core.
- DXF export as the route into Alibre: dropped in favour of the Alibre API.
