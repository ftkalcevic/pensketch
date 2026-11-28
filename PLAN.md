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

### 1. Sketch app basics (Windows only) - done

A C++ Win32 app with pressure ink, the pen's eraser end, undo and redo, and
saving and loading strokes as JSON. Includes the pen readout (pressure, tilt,
buttons, hover, message and point rates) from the earlier test-bench idea.
Details are in "Step 1 as built" below.

### 2. Ink to geometry on request - reworked after pen tests

Select some strokes, or tap "clean up", and the app turns them into lines,
arcs and circles, joining strokes that meet into closed shapes. It also
suggests constraints it can see (horizontal, vertical, perpendicular,
parallel, tangent, concentric, equal length), which can be accepted or
ignored. The raw ink stays underneath, so you can switch back. Details are
in "Step 2 as built" below.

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
- Visual Studio 2022 (MSVC 19.44) builds everything with no errors or
  warnings, and all 111 tests pass on Windows.
- First hand test: drawing with the pen, touch and mouse works, and pressure
  works. This pen reports no tilt, which is fine for diagram sketching (see
  `docs/README.md`).

### Left for later steps

- Lower latency: a flip-model swap chain with a waitable object, front-buffer
  style drawing and prediction. Measure first by filming the screen in slow motion.
- Partial erasing (cutting strokes), selection and moving strokes.
- Touch gestures for pan and zoom.

## Step 2 as built

Reworked on 28 November 2026 after Frank's pen tests. The first version
looked at one stroke at a time and asked for the most detailed chain of
lines and arcs that followed the ink closely. So a wobbly straight line came
out as a line plus an arc, and a rectangle drawn in several strokes, or left
open, stayed in pieces. The rework asks for the simplest explanation of the
ink instead, and joins strokes into shapes.

### How it works

1. **Clean up (C).** Fits the selected strokes, or with nothing selected
   every stroke not fitted yet.
   - **Loops.** A stroke is closed when its ends meet, or when it crosses
     itself or comes back to its own path near the ends. Circles are often
     drawn with a lead-in or an overlap; those tails are cut off.
   - **Circles.** A closed loop with no sharp turn (one is allowed, where
     the pen started) that a circle fits within a quarter of its radius
     (rms) is a circle. Hand-drawn circles are lopsided, so this is
     generous. A closed loop that comes out as arcs only is also a circle.
   - **Corners** are found as before (ShortStraw, plus a 35 degree turn
     check). Pen hooks and flicks at the ends are cut off.
   - **Simplest fit between corners.** Each run between corners is covered
     with the fewest pieces that are each acceptable, lines before arcs. A
     line is acceptable when the ink strays from it by up to 4.5% of its
     length (rms) and 12% at the worst point, and neither end turns away by
     more than 40 degrees: hand-drawn lines bow and dent. An arc must turn
     at least 45 degrees, fit within 3.5% of its radius (rms), and explain
     the ink at least twice as well as two straight lines with a bend
     (otherwise it is a quickly drawn corner).
   - **Tidying.** Lines in one run that one line still covers merge (a
     bowed or dented side), and so do lines across a "corner" that turns
     less than half the corner angle (a wobble taken for a corner). Two
     lines in one run that turn sharply with no corner between them were a
     rounded corner: an arc goes between them if line, arc, line fits far
     better. Short scraps between two long lines (a messy corner, or the
     seam where a loop was closed) are dropped, and the lines meet where
     they cross.
   - Allowances grow with what is drawn; the 0.35 mm hand wobble (divided
     by the zoom) is only a floor, for small strokes.
2. **Joins inside a stroke** become coincident constraints straight away.
3. **Joins across strokes** (new module `sketch_join`). Loose ends of the
   new geometry that meet, cross or nearly meet are joined, also as
   coincident constraints. Two lines are extended or trimmed to where they
   cross (each end moving at most 35% of its line); other ends meet halfway
   if the gap is under a quarter of the shorter piece. Nearly parallel lines
   only join end to end, so two lines side by side are left alone. A line
   drawn across a corner, sticking out a little past both sides, is taken
   as a chamfer: the corner is cut back to it. Existing geometry is joined
   to but not moved.
4. **Suggestions.** Likely constraints on the new geometry appear as green
   labels. H and V are suggested within 12 degrees, perpendicular (lines
   that meet) and parallel within 12 degrees. Parallel, equal length and
   equal radius are only suggested within one shape (primitives linked by
   joins), so a row of rectangles or circles doesn't give a suggestion for
   every pair. Tap a label to switch it off (grey) or on. Enter accepts the
   green ones; Esc rejects all.
   - **Finger-sized labels** (added at Frank's request). Suggestion labels
     are 8.5 mm across on the glass, with an 11 mm touch target, and the
     accepted-constraint labels (K) 5 mm. Pixels per millimetre come from
     the screen's physical size (`core/screen_size`): a size entered in
     Options > Screen size (diagonal, width x height, or a bar matched to a
     credit card; saved per monitor in `%APPDATA%\pensketch\settings.json`),
     else the EDID of exactly the monitor the window is on, if it passes a
     shape and density check, else the DPI setting. In a Remote Desktop
     session local EDIDs are ignored. When one output is duplicated on
     several displays (a laptop on a dock), the built-in panel wins: the
     first version read a docked BenQ's 708 x 399 mm on Frank's Lenovo this
     way. The readout names the monitor and the source; Options > Screen info
     lists every monitor Windows reports, with a Copy button. The Windows
     side only queries the OS (`windows/src/display_metrics`); it is read
     again when the window moves to another monitor or the display changes.
     The label sizes are worked out in the core (`touch_sizes`). Crowded labels take the
     nearest free spot around their constraint, with a leader line.
   - **Preview** (added at Frank's request). While suggestions are showing,
     what Enter would give is drawn over the geometry as a lighter, dashed
     blue line, in every display mode. It is the same solve Accept does,
     run on a copy (the document and undo are untouched), and it follows
     the labels: switch one off and the preview changes. It goes when the
     suggestions are accepted, rejected or undone. If the switched-on
     suggestions can't all be met, no preview is drawn and the readout
     says so.
5. **Accepting** adds the constraints and tidies the geometry with a small
   least-squares solver (Levenberg-Marquardt), which moves things as little
   as it can. If constraints conflict, or could only be met by shrinking
   something to nothing, the readout says so; Ctrl+Z undoes. The solver
   works one shape at a time (primitives linked by constraints): on Frank's
   43-stroke sheet the whole solve went from about 3 s to 14 ms in a Debug
   build.

Clean up and accepting are each one undo step. Erasing a stroke, or touching
its geometry with the eraser, removes the stroke with its geometry and
constraints (undo brings them all back).

### Core modules

| Module | What it does |
|---|---|
| `primitive` | Line, arc and circle; arcs through three points; lengths, tangents, distances, polylines |
| `fitting` | Line and circle fitting, resampling, corner finding, loops, and `fitStroke` |
| `sketch_join` | `joinEnds`: joins loose ends across strokes, extends or trims lines to meet, cuts chamfered corners |
| `constraints` | Constraint types, `inferConstraints` (suggestions) and `solveConstraints` (the solver) |
| `document` | Holds geometry and constraints; removing a stroke removes what was fitted from it |
| `ink_controller` | Select and Erase tools, clean up, suggestions, accept, reject |
| `scene_renderer` | Display modes, geometry, constraint and suggestion labels, the lasso |
| `sketch_io` | File format version 2 adds geometry and constraints (version 1 files still open) |
| `ribbon` | The large-button strip: groups, layout for a width and DPI, hit testing, press and hover, drawing through `Canvas` |

A developer tool, `pensketch_fitdump in.json out.json [accept]`, runs Clean
up (and optionally accepts) on a saved sketch, prints what each stroke
became and saves the result.

### Controls added

| Action | Key |
|---|---|
| Draw tool / select tool / erase tool | D / S / E. In select: draw a loop round strokes, or tap one |
| Select all | Ctrl+A |
| Clean up into geometry | C |
| Accept suggestions / reject all | Enter / Esc (tap a label to switch one) |
| Ink only, ink and geometry, geometry only | V cycles, or the View menu |
| Show constraint labels | K |
| Zoom in / out / back to 100% | Ctrl+= / Ctrl+- / Ctrl+0, or two fingers |
| Pan | One finger (unless fingers draw), or right-drag |

### Ribbon (for pen and finger, no keyboard)

Added at Frank's request for tablet mode: a strip of large buttons along
the top of the window, drawn with Direct2D, with icons from the Windows 11
icon font (Segoe Fluent Icons, or Segoe MDL2 Assets on Windows 10).

| Group | Buttons |
|---|---|
| File | New, Open, Save, Save as |
| Edit | Undo, Redo, Clear all |
| Tools | Draw, Select, Erase, Select all |
| Sketch | Clean up, Accept, Reject |
| View | Ink, Both, Geometry, Labels, Zoom in, Zoom out, 100% |
| Options | Fingers draw, Readout |

- Buttons are at least 56 x 60 DIP with an icon and a label, scaled for the
  screen's DPI, and never under 9 mm on the glass (using the same physical
  screen size as the labels). The tool, display mode and settings that are on are
  highlighted with a blue bar; Undo, Redo, Accept and Reject are greyed out
  when there is nothing to do.
- A command runs when the pen, finger or mouse lifts over the button it
  pressed (sliding off cancels). Touching the ribbon never draws or moves
  the page. Buttons send the same command ids as the menus and shortcuts.
- In a narrower window the labels and group captions go first (icons only,
  48 DIP), then the groups wrap onto a second row. The page starts below
  the ribbon.
- The layout, hit testing and press/hover state are in the core
  (`ribbon.h`, with tests); only drawing and Win32 input are in `windows/`.
- New with it: the Erase tool (the pen tip, a finger or the mouse erases,
  for pens without an eraser end), finger pan and pinch zoom, and zoom in
  and out commands.

### Checked so far

- **Frank's sample sketch** (`tests/data/frank_sample2.json`, 43 strokes in
  six rows), before and after the rework:

  | Row | Wanted | Before | After |
  |---|---|---|---|
  | 8 rectangles (1, 2 or 4 strokes) | 4 lines, closed | 0 of 8: 1 to 4 stray arcs each; multi-stroke ones not joined | 8 of 8 |
  | 9 circles (lopsided, lead-ins, overlaps) | 1 circle | 0 of 9: 3 to 6 arcs and lines each | 9 of 9 |
  | 5 slotted rectangles | 8 lines closed (round slot: 7 lines and 1 arc) | 0 of 5: 2 to 4 stray arcs each | 5 of 5 |
  | 3 chamfered rectangles | 5 lines closed | 0 of 3 (one had the right lines but wasn't joined) | 3 of 3, including the chamfer drawn across the corner |
  | 3 horizontal, 5 vertical lines | 1 line, H or V suggested | lines right; H/V only within 5 degrees | 8 of 8, H/V suggested |

  After accepting the suggestions, every rectangle side is exactly
  horizontal or vertical and the solver converges. Pictures are in
  `docs/images/` (`step2-before.png`, `step2-after-cleanup.png`,
  `step2-after-accept.png`). These per-row results are tests
  (`tests/test_real_strokes.cpp`), as is the first pen test's rectangle
  (`tests/data/frank_rectangle.json`).
- Clean up of all 43 strokes takes about 0.4 s in a Debug build.
- 204 core tests pass with VS 2022 (Debug, x64), with no warnings. Tests that
  encoded the old behaviour were changed: a 60 degree bump of a big circle
  is now a line, not an arc (the test now checks that a quarter circle is
  an arc and a 40 degree bow is a line); a 25 degree bend is now one line
  (the test now checks that a 45 degree corner is kept and a 15 degree bend
  merges); parallel, equal length and equal radius between separate shapes
  are no longer suggested. With the ribbon and the Erase tool added, 213
  tests pass; with the preview, 217; with finger-sized labels, 222.
- The robustness check on synthetic strokes (random wobble on every point,
  much rougher than a real pen), out of 30:

  | Wobble | Rectangle | Slot | Circle | L | Line, arc, line | Corner hook | Landing flick |
  |---|---|---|---|---|---|---|---|
  | 0.15 mm | 30 | 30 | 30 | 30 | 30 | 30 | 30 |
  | 0.3 mm | 30 | 25 (was 30) | 30 | 30 | 27 (was 30) | 30 | 30 |
  | 0.5 mm | 29 | 10 (was 25) | 29 (was 30) | 30 | 22 (was 23) | 30 (was 27) | 30 (was 29) |

  The slot with heavy random wobble is the weak spot: the generous line
  allowance lets a straight side run into the round end. Real pen strokes
  wobble smoothly and didn't show this, but slots and rounded corners are
  the next thing to try with the pen.
- Known trade-offs: arcs flatter than about 50 to 60 degrees come out as
  lines, and a real bend of less than about 17 degrees is taken as one
  line. A tap to switch a piece between line and arc (a step 4 idea) would
  cover these.
- Still to do: more pen testing, especially slots, rounded corners and arcs.

## Pen facts (from the earlier research)

| | Lenovo pen on Windows 11 |
|---|---|
| Pressure | 1024 to 4096 levels depending on the pen; the API gives 0 to 1024 |
| Tilt | Usually (Lenovo Pen 2 and newer). Frank's pen reports none |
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
