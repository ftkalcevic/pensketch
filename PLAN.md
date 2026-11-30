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

### 2a. Drawing on from geometry, and editing - in progress

Frank's list after using step 2: automatic line continuation and joining;
tangents when a line is extended with a curve, or a curve with another
curve; editing converted shapes. Fixed first: tapping a suggestion label
with a finger panned instead of switching it. Details are in "Step 2a as
built" below.

### 2b. Text - in progress

Text for labelling things on the sketch now, and for dimensions later.
Three ways in: write it with the pen, type it, or use the on-screen keyboard.
The plan is in "Step 2b plan: text" below, what is built so far in "Step 2b
as built".

### 3. Into Alibre through the API

On the desktop, read the saved sketch JSON and build it in Alibre as real
sketches, the same Alibre API approach used in earlier projects. Build it up
in stages: geometry first, then constraints, then dimensions. Record in
`docs/` what maps cleanly and what doesn't. Splines (added in 2a) go across as
B-splines: Alibre's sketch API has B-spline figures (control points, knots
and degree), which is why the file stores them that way.

### 4. A light layer for intent

A few simple cues that keep sketching free-form:
- Handwritten numbers next to a line become dimensions (Windows handwriting
  recognition, `InkAnalyzer`).
- ~~The barrel button draws construction lines.~~ Superseded: the barrel
  button is Select (Frank), see below.
- A small mark sets a centre or axis.

These map onto Alibre dimensions and constraints. Whether to add standard
parts (bearings, motors) gets decided after this step.

### 5. Step 3D: freehand 3D sketches, interpreted (confirmed, Frank, Nov 2026)

Frank chose freehand 3D: draw a 3D object on the page as on paper, then
**3D clean up** interprets the drawing into solids, the way Clean up turns
ink into lines and arcs. The 3D lives in this app; Alibre only on export
("bridge"). The 2D side is frozen except for bug fixes and what 3D needs (it
becomes the profile and face sketcher for 3D).

The pipeline for 3D clean up:
1. 2D clean up of the strokes: lines and (new) ellipses.
2. The three axis directions of the drawing: cluster the line angles
   (isometric / axonometric first: verticals and about plus and minus 30
   degrees; vanishing points for perspective later).
3. Label each edge with its axis (or "other" for sloped edges).
4. Junctions into a graph; vertex depths by least squares with edge-on-axis,
   parallel and square constraints (Lipson and Shpitalni style optimisation),
   lengths at true scale.
5. Ellipses into circles in the plane square to an axis (their tilt says
   which face): cylinders, bosses, holes.
6. Faces from cycles in the graph, then a solid (box, extruded outline,
   cylinder; holes as cuts).
7. Shown as a preview with alternatives where the drawing is ambiguous
   (Necker cube: which way the box faces), to accept or reject like
   constraint suggestions.

Order of work:
1. Core 3D model and the 3D view: done (milestone 1, below).
2. 3D clean up for boxes and orthogonal shapes (blocks, L shapes, steps),
   and cylinders: done (milestone 2, below).
3. Holes and bosses from ellipses on faces.
4. Dimensions on 3D edges, then the Alibre bridge (each body a part: a
   sketch and an extrude or revolve; placed in an assembly).
5. Later: perspective drawings, sloped faces, revolved shapes from a half
   outline, sketching on a face of a solid in the 3D view.

### Frank's sample 3D sketches (tests/data/frank_3d_samples.json)

Set 1, five objects, 31 strokes (`docs/images/frank-3d-samples.png`):
a cube in isometric style, a smaller cube and a long box in oblique
(cabinet) style (front face square-on, depth edges at about 40 to 50
degrees), an upright cylinder, and a wedge (triangular prism). Visible
edges only, no hidden lines. Mostly one edge per stroke, a few strokes with
two or three edges (corners are found), gaps and overshoots of 2 to 5 mm at
corners, wobble up to 2 to 3 mm, and one stray tap. The cylinder's top
ellipse is one closed stroke; its bottom is a shallow front half-ellipse.
Today's 2D Clean up gets every straight edge right, splits the multi-edge
strokes at their corners, but turns the top ellipse into lines and a small
arc and the bottom half-ellipse into a line: ellipse fitting is needed.

Set 2 (tests/data/frank_3d_samples2.json, `docs/images/frank-3d-samples2.png`),
six objects in 42 strokes, all isometric: an L block whose whole top outline
is one wobbly stroke, a step (an L lying down) with multi-corner strokes, a
box with a small hole on top, a thin plate with a hole (an outer ellipse and
the hole's inner wall as a partial ellipse), a lying cylinder whose end
ellipse is drawn in the same stroke as its top line, and a cube with a hole
(the hole's inner wall shown). Visible edges only, a stray tap or two.

What this changes for milestone 2:
- Find the axis directions from the drawing (clusters of line angles), not
  assume isometric: oblique drawings have one axis horizontal on the page.
  Vertical is vertical in every sample.
- Make the extrusion the main shape: a face outline plus parallel edges
  going back covers the boxes, the long box and the wedge (whose outline
  has a sloped edge). Boxes are just four-sided extrusions.
- Join corners with a bigger tolerance (about 5 mm) than 2D Clean up.
- Ellipses and half-ellipses early (the cylinder), paired by the lines
  joining them.
- Hidden faces from visible ones (parallel and symmetric completion).
- These samples become the regression tests for 3D clean up.

### Step 3D, milestone 2 as built: 3D clean up

- `ellipse` (core): direct least-squares ellipse fit (Fitzgibbon, in Halir
  and Flusser's stable form), with distance, how far round the points go
  and closed / open. 2D Clean up is unchanged (it doesn't use ellipses yet);
  3D clean up uses them: whole strokes, or the first or last few pieces of
  a stroke that goes round (a cylinder's end drawn on into its side).
- `sketch3d` (core): strokes to straight edges (the 2D fitter) and
  ellipses; objects by what touches what (7 mm); per object, the axis
  directions from clusters of edge angles (vertical is Z; a near-horizontal
  cluster means oblique: X across, Y going back; otherwise X down to the
  right, Y up to the right; a missing one borrowed from the page or
  mirrored); corners joined, edges labelled (15 degrees, upright a little
  looser), edges drawn in two pieces or with a wobble at a corner merged;
  3D corners from the axis edges by breadth first then relaxation (least
  squares), corners on sloped edges lifted into their face. The extrusion
  axis is the one whose visible end face is a closed outline with the most
  corners and fewest sloped edges (then most edges, then Z). Boxes are
  four-cornered square outlines. Cylinders: a closed ellipse with two
  parallel side lines from it (radius from the ellipse's width, length from
  the sides, axis Z if upright, else X or Y). Leftover small shapes inside a
  body's outline count as holes (noted, not cut). Lengths at full drawn
  length (isometric drawing, cavalier oblique); the cabinet reading halves
  oblique depths. Each body is placed in the world where it was drawn, on
  the ground.
- App: **3D clean up** (3D group, Ctrl+Shift+C) reads the selected strokes
  or every stroke not yet read. Each body found shows its recovered edges
  over the ink (hidden dashed) and a 3D label: tap for half depth (oblique),
  off, on. Enter adds them (solids, strokes marked `solid` and faded, one
  undo step) and shows the 3D view; Esc drops them.
- Results on Frank's samples (tests/data/frank_3d_samples.json and
  frank_3d_samples2.json): all 11 objects read. Set 1: cube (box, about
  51 x 39 x 43), oblique cube (box, depth 25), upright cylinder (r 22, 54
  long), long oblique box (15 x 82 x 20), wedge (triangular prism). Set 2:
  L block (six-sided extrusion), step (six-sided extrusion), box with a hole
  (box + hole), plate with a hole (thin box + hole), lying cylinder (along X,
  r 16.5, 71 long), cube with a hole (box + hole).
- Not yet (milestone 3 on): cutting holes and adding bosses, cylinders on a
  face (a boss on a box as one part), Necker flips (seen from below),
  sloped faces other than an extruded outline's, perspective drawings, and
  the per-object choice of which way an oblique drawing's depth goes.

### Step 3D, milestone 1 as built: the 3D model and view

- Core (portable): `math3d` (Vec3, quaternions, 4x4 matrices, bounds),
  `camera3d` (orbits a target: yaw about Z, pitch; orthographic at true size
  or perspective; project / unproject; orbit, pan, zoom about a point, fit;
  standard views iso, front, top, right), `solid` (polyhedra with planar
  faces: box, extruded outline; cylinders; tessellation with crease and
  silhouette edges; drawing: flat shading and visible edges, painter's
  order over small pieces so stacked solids sort right; ground grid; axis
  triad). Solids live in the Document (`setSolids`, undo with
  `SolidsCommand`) and the file (version 7, optional `solids`).
- Rendering goes through the same Direct2D canvas as the page (no Direct3D
  yet): exact enough for separate convex solids; a depth buffer (Direct3D
  11) comes in when solids overlap or are cut.
- App: ribbon **3D** group (Sketch, 3D, Fit, Iso, Front, Top, Right,
  Perspective, Test solid), F3 / F4 / Home. Pen or one finger turns the
  view, pen with the barrel button moves it, two fingers move and pinch to
  zoom, mouse left drag turns, right drag moves, wheel zooms.

### 6. The 3D-first workspace (Frank, Nov 2026)

The separate page (Sketch) and 3D views and the F3 / F4 toggle are gone. The
main view is one 3D workspace, and every 2D sketch lives on a plane. Frank
chose OpenCASCADE (OCCT) as the geometry kernel for 3D features.

1. **Milestone 1: done** (as built below): the workspace, planes, sketches
   on planes, sketch mode, picking, the model tree, file format 8, and the
   OCCT dependency set up (not used yet).
2. **Milestone 2: done** (as built below): Extrude and Cut through OCCT
   behind `core/include/pensketch/kernel.h`, file format 9, Direct3D 11
   drawing with a depth buffer, sketching on faces of the part.
3. Milestone 3: more features (revolve, fillet, holes), references to faces
   and edges beyond the basic face-plane, and the Alibre bridge.

### 3D-first workspace, milestone 1 as built

- Core (portable, unit tested in `tests/test_workspace.cpp`, 17 tests):
  - `plane`: origin, normal, X axis (Y = normal x X); plane mm and sketch mm
    (y down, the page's frame: world = origin + x X - y Y) to world and
    back; ray-plane; the origin planes XY (id 1, normal +Z), XZ (2, normal
    -Y), YZ (3, normal +X); `screenToSketch` (the ray cast onto the plane);
    `lookingAt` (the camera straight at a plane, X right; exact for level X
    axes and vertical normals, which is every plane the app makes).
  - `design`: the planes, the sketches in order (`std::list`, so the ink
    controllers' references stay good), each a plane id plus the existing
    2D `Document` unchanged; the design's own solids (Test solid); the
    camera; the active sketch; an empty `Feature` list for milestone 2;
    bounds and the planes' display size; `sketchGeometryInWorld` (geometry
    and unfitted ink as world polylines, for the platform layer and picking).
    Solids 3D clean up reads stay in their sketch's Document with their
    strokes (one undo history), and `allSolids()` gathers them.
  - `picking`: the pick ray; ray against polyhedron faces and cylinders
    (ends planar, side not); `facePlane` (a face as a plane, X level);
    `pickAt`: sketch geometry within a few pixels first, then the nearest
    planar face (a round side hides what's behind), then the origin
    planes' display squares.
  - `plane_canvas`: a Canvas adapter that draws the 2D renderer's output on
    its plane through the camera (flat pixels -> sketch mm -> world ->
    screen; marks keep their pixel size), with fading for other sketches;
    `sketchView` gives the ViewTransform that makes flat pixels the screen
    when looking straight at the plane, so the 2D tools' tolerances, the
    floating bar, the text box and the number pad work unchanged.
  - `model_tree`: the panel's rows (origin planes, sketches), layout in
    finger-sized rows, hit testing, hover, collapse, drawing via Canvas.
  - `camera3d`: `blendCameras` and `easeInOut` for the camera moves.
  - `sketch_io`: file format 8 (planes, sketches with a version 7 `content`
    each, solids, an empty features list, camera, active sketch); files of
    version 7 and older load as "Sketch 1" on XY with their solids.
  - `kernel.h`: an empty `GeometryKernel` interface and `makeGeometryKernel()`.
- `kernel/` (platform-free): `kernel_occt.cpp` (reports the OCCT version)
  when `PENSKETCH_WITH_OCCT` finds OCCT, else `kernel_none.cpp`. The app
  builds either way; Help > About names the kernel. vcpkg manifest
  (`vcpkg.json`, feature `occt`) and the `vs2022-x64-occt` preset;
  `-DOpenCASCADE_DIR` works for an installed OCCT too.
- Windows: one InkController and undo history per sketch; `ink()` is the
  sketch being edited, or outside sketch mode the current free ink sketch.
  Pointer input takes a screen-to-sketch function (the ray cast). The
  window opens in Iso; origin planes drawn as translucent labelled squares
  with the origin's axes; hover and tap highlight planes, flat faces and
  sketches; the model tree on the left (8 mm rows, 46 mm wide, folds to its
  header). Sketch (ribbon) on a plane or face enters sketch mode: the camera
  eases (380 ms) to look straight at the plane, a grid is drawn, the ribbon
  shows the 2D groups and Finish sketch; Esc with nothing pending finishes.
  An empty sketch you leave goes away. Touch: sketch mode pans and zooms,
  outside it one finger orbits and two pan and zoom; a tap picks. The pen
  outside sketch mode: a tap picks, a stroke is free ink on the screen plane
  (a new "Free ink" sketch when the view has turned), the barrel button
  orbits. Other sketches dimmed while one is edited. The D2D cache holds the
  scene and is redrawn when content or the camera changes.
- Not yet: Direct3D (sketches draw over solids, painter's order); 3D clean up
  still places solids by the drawing's position on its plane, not where it
  was drawn in 3D; no deleting or renaming sketches or planes in the tree;
  undo for adding sketches (they are kept, an empty one is removed on
  finish).

### 3D-first workspace, milestone 2 as built: Extrude and Cut

- Core (portable, `tests/test_features.cpp`, 10 tests; the OpenCASCADE ones
  run in the OCCT build):
  - `profile`: closed loops from a sketch's geometry (not construction) as
    the bounded faces of the planar graph the pieces make (walked turning
    clockwise at each node; dangling pieces pruned); pieces split where
    another's end lands on them and where lines cross; circles split into
    arcs where two or more ends land on them; regions = a loop minus the
    loops directly inside it (holes); a point inside each region; ear-clipping
    triangulation with holes bridged in (for the simple kernel).
  - `feature`: Extrude and Cut; the sketch, a point inside each region used
    (found again on every rebuild, so the feature follows sketch edits),
    depth type (blind, symmetric, through all), depth, flipped. Face tags:
    feature + role (start cap, end cap, side from sketch piece N) + index.
  - `kernel.h`: the interface (reset, apply a feature, faces, mesh with
    triangles, normals, face per triangle, edge polylines and volume).
    `simple_kernel`: plain extrusions as separate pieces, cuts refused.
  - `regenerate`: features in order through the kernel; failures flagged
    and skipped; planes attached to faces follow them as the part is built
    (before each feature whose sketch is on one), reported as moved planes;
    an optional preview feature replaces its stored one (or is appended).
  - `design_history`: undo and redo of feature add, edit and delete (and the
    design's own solids) as before/after snapshots.
  - `picking`: the part's faces (ray against triangles) as BodyFace picks
    with their tags; sketch geometry hidden behind a surface no longer wins
    over the face in front of it.
  - File format 9: `features`, and `planes[].face` for planes on faces.
- `kernel/kernel_occt.cpp`: wires from lines, arcs (GC_MakeArcOfCircle),
  circles and B-splines (clamped or periodic, as `spline.h`); faces with
  holes (ShapeFix_Face fixes orientation); BRepPrimAPI_MakePrism; first and
  last shapes are the caps, Generated(edge) the sides (each profile edge
  matched back to its sketch piece by where its middle lies);
  BRepAlgoAPI_Fuse / Cut with Modified / IsDeleted carrying the tags;
  through all from the part's bounding box; BRepMesh tessellation with
  surface normals from the UV nodes; edges by GCPnts_TangentialDeflection.
  Tags are stable across depth edits (tested). The OCCT preset is the normal
  build; CMake finds Visual Studio's own vcpkg when VCPKG_ROOT isn't set;
  the OCCT DLLs are copied next to the exe and the tests (TARGET_RUNTIME_DLLS).
- Windows: `d3d_scene` (Direct3D 11, flip-model swap chain, 4x MSAA
  resolved into the back buffer, depth buffer, one small shader: lit or
  flat, depth bias for edges and highlights, translucent planes). Direct2D
  draws the overlay on the same swap chain (an ID2D1DeviceContext on the
  back buffer); with no Direct3D the old Direct2D painter path is used (the
  part drawn as depth-sorted triangles). Sketches are drawn on top, so
  geometry on faces stays visible. The part is drawn see-through in sketch
  mode. Extrude / Cut (Model group, and the Sketch mode group, which
  finishes the sketch first): regions shaded, tap to choose; an orange arrow
  to drag along the direction; a depth label that opens the number pad; a
  floating bar (OK, Cancel, Depth, Flip, Symmetric or Through all); live
  preview (the part is rebuilt with the edited feature). Features in the
  tree (failed ones in red), double-tap to edit, Delete. Sketch on a flat
  face of the part: the plane is attached to the face's tag.
- Checked in the app: a plate from a rectangle on XY, a hole cut through
  from a circle on its top face, a boss extruded from a circle on the top
  face; the plate edited deeper by dragging the arrow (the hole and boss
  follow the top face); undo.
- Not yet: revolve and other features, picking edges, choosing which body a
  feature joins (everything is one part), a feature's sketch on a face of a
  later feature (rebuild order), deleting sketches with undo.

### 3D sketches read against the view (Frank: "If I have rotated view, the lines of the ink sketch should be oriented with the view")

- Core `sketch3d`: `ViewAxes` from the free ink's plane (the screen plane
  when it was drawn): the world X, Y and Z as page directions and
  foreshortening. With it, edges are labelled against those axes instead of
  clustering (if at least 60% of the drawing follows them), corners are
  where their edges' lines meet (least squares; corners joined within
  3.5 mm), depths come from the view, sizes snap to 0.5 mm, cylinders take
  the axis their sides follow, and bodies are placed on the ink's plane
  where drawn. An axis pointing (nearly) at the viewer, or two axes in line
  on the screen, falls back to the old reading, with a note why.
  `restBody` slides a body along the line of sight until its lowest part
  rests on what's under it. `featureFromBody`: a closed sketch (outline or
  circle) on an origin plane when the body sits on one, else on a plane
  square to the extrude, plus the depth.
- Tests (`tests/test_view3d.cpp`, 5): boxes through six cameras (iso,
  turned 30 / 60 / -30 degrees, high, perspective), an L block and an
  upright cylinder through three, with hand wobble and overshoot: sizes
  within 1 mm (perspective 2.5), on the true line of sight, resting where
  the true one is; features from bodies; the edge-on note.
- App: free ink's 3D clean up uses the view; Enter turns those bodies into
  a sketch and an Extrude each (plane attached to a face of the part when
  the body sits on one), one undo step, the ink faded as read. Axis guides
  (Options, on by default): faint X / Y / Z lines through the pen as a stroke
  starts on the 3D view.
- Not yet: snapping the stroke itself to an axis while drawing, sloped
  faces, holes and bosses drawn on a face, perspective read exactly.

### 3D wireframe preview and 3D ink (Frank: "show the proposed 3d fit as a true 3d wireframe ... can the sketch be transformed into 3d")

- Core: `wireframe(solid, toViewer)` gives a solid's edges in world space
  (polyhedron edges seen when a face next to them faces the viewer;
  cylinders as seen / hidden runs of their circles and two silhouette
  lines). `liftInk(body, strokes, view)` moves each ink point onto the
  nearest edge of the body as drawn on the page (within 4 mm), at that
  edge's depth; points on no edge go to the depth of the body's middle.
- App: after 3D clean up of free ink the bodies are rested where Enter will
  put them; each waiting suggestion is drawn every frame through the live
  camera (dashed edges, hidden ones fainter, faint faces) with its ink lifted
  onto it in place of the flat strokes. Turning the view doesn't touch the
  suggestions. **Keep 3D ink** (Options, on): Enter keeps the lifted ink
  with the feature (`Design::ink3d`), drawn faded in place of the flat
  strokes while the feature exists; saved as `ink3d` (format version 10).
- Tests (`tests/test_view3d.cpp`, 3 more): the wireframe is the same in
  world space whatever the camera; lifted ink lies on the box's edges
  through synthetic cameras; ink3d round trips.

### Clean up keeps long straight starts (curl fix)

- A stroke's straight start before a curl back was dropped as a "hook":
  the hook allowances were only relative (20% of the next run). Now capped
  at `FitOptions::maxHookMm` (6 mm); a lead-in or run-out of a closed loop
  longer than that which leaves the loop is fitted as its own pieces.
  Tests: `tests/test_fit_coverage.cpp` (every fitted stroke covers its ink,
  including Frank's sample files).

### Splines straight from the ink (Frank: "To spline should revert back to the original ink, but in spline form")

- "To spline" on a cleaned-up piece: every piece made from the same
  stroke(s), if they run end to end, becomes one spline (chainToSpline keeps
  the outside joins and tangents), then refitted to the whole of the ink,
  end to end (strokes chained end to end; an end held only where it joins
  something else). No ink (a piece made without a stroke): the old fit.
- Ink to spline (`InkController::inkToSplines`, ribbon **Spline**, the
  lassoed-strokes bar, the Sketch menu): the selected strokes, or all ink not
  yet fitted, as splines: one per stroke, or one across strokes whose ends
  meet (1.5 mm); closed strokes closed. A dashed preview; Enter adds them
  (one undo step, replacing those strokes' old geometry), Esc drops them.
  **Ink as spline** (Options) makes Clean up do this.
- The fit: tolerance 0.18 mm rms (or the zoom's jitter), up to one control
  point per 4 mm (6 to 40), more added while any ink is over 0.5 mm off.
- No file change: splines keep their strokes (`stroke`, `alsoStrokes`) as before.
- Tests (`tests/test_ink_spline.cpp`, 5): back to the whole stroke from one
  piece (within 0.8 mm of the ink, ends on the ink's ends, one undo step);
  joins to neighbours kept; direct fitting of an open wiggle, a closed blob
  and two strokes drawn end to end; replacing cleaned-up pieces; save and
  load; the no-ink fallback.
- Found on the way: Clean up (`fitStroke`) drops the straight lead-in of an
  S-shaped stroke that doubles back under it (20 mm of ink unused). Not fixed yet.

### Ribbon tooltips (Frank: "Can you add tooltips to the ribbon menu options?")

- Each ribbon button carries its tooltip with its definition (`RibbonButton`:
  `tip`, `key`, `whyDisabled`); a test checks every button in
  `buildRibbonGroups` has one.
- `Ribbon` (core): shown after 500 ms of pen or mouse hover, or a 600 ms
  finger hold (whose release then doesn't press the button); hidden after
  5 s, when the pointer leaves, or on a tap; text "Name (key)" and what it
  does, or "Not now: ..." for a greyed-out button. Drawn below the button
  (12 mm clear of a finger), text 2.8 mm high on the glass, kept on screen.
- Tests: hover timing and hiding, the long press, the lines.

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
- Partial erasing (cutting strokes). (Selecting strokes, and touch pan and
  zoom, are done.)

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

## Step 2a as built

### Finger taps on labels

With fingers panning (Fingers draw off), every finger went straight to
panning, so a tap on a suggestion label never reached the label. Now a
finger that lands on a label waits: lifted within 3 mm (on the glass) and
0.8 s it switches the label; moved further it pans; a second finger makes it
a pinch. Off a label it pans at once as before. With Fingers draw on, a tap
on a label switches it instead of leaving a dot of ink. Windows' own
press-and-hold rings and tap ripples are turned off for the window. The
tap-or-pan decision is core (`touch_gesture`), tested.

### Auto join: drawing on from line and arc ends

On by default; Options > Auto join (ribbon and menu) turns it off. When a
stroke starts or ends within 3.5 mm (on the glass, so it follows the zoom) of
the end of a line or arc, it is fitted the moment the pen lifts and joined
there, instead of waiting for Clean up:

- **Straight on**: a line leaving a line's end within 10 degrees of its
  direction is put exactly in line (coincident + parallel). It stays a
  second, collinear line rather than lengthening the first: each primitive
  belongs to one stroke, so erasing or undoing the new stroke takes away
  exactly what it added. Merging the pair into one line can come with
  editing.
- **Tangent**: a curve leaving a line or arc end within 20 degrees of its
  direction becomes an arc exactly tangent there (a least-squares arc with
  its centre held on the normal at the join), with coincident + tangent
  constraints. A straight line leaving an arc's end that way is tangent too.
  Arc on from arc (an S bend or a tighter turn) works the same way.
- **Corner**: anything leaving at a clearer angle is pinned to the end
  (coincident only).
- **End**: a stroke that finishes on another free end is pinned there too
  (coincident), so a gap can be bridged in one stroke. If the stroke is a
  single curve that leaves tangentially and ends on an end, the arc goes
  exactly through both.

A ring shows at the end the pen is over (hovering or drawing), and at the
end the stroke started on, so you can see it will join. The stroke and its
join are one undo step. A stroke that starts and ends away from geometry
stays ink until Clean up, as before. Logic is in core (`continuation`,
`InkController::autoJoinStroke`), with tests for snapping, straight on,
corner versus extension, tangent arcs off lines and arcs, ends, undo, the
switch, the ring, and a hand-wobbled line-then-rounded-corner stroke.

A stroke that *arrives* at a line or arc end along its direction is made
tangent there too (the arc that leaves the end backwards and reaches the
stroke's start, or a line swung into the arc's direction), so a fillet can
be drawn from either end. A single arc can't be tangent at both ends, so
when it already left tangentially its far end is a corner.

Fixed along the way: the first version gave a collinear or tangent-arriving
piece's constraints the wrong primitive id (0), so those joins did nothing.
Tests now check every constraint names real primitives.

### Editing converted shapes (Select tool)

- **Handles**: in the Select tool every line and arc end shows a dot; the
  selected piece also shows its middle (lines and arcs) or centre and rim
  (circles). They are ~2 mm dots with a ~3.5 mm reach on the glass.
- **Drag** a handle with the pen, the mouse or a finger (a finger on a
  handle drags it instead of panning). The handle is pinned where the
  pointer is and the constraint solver re-solves only that shape (its
  connected constraints) on every move, so joined pieces follow and
  horizontal, vertical, tangent and the rest keep holding: dragging a
  corner of a constrained rectangle keeps it a rectangle. One undo step per
  drag. An end moves that end; a line's middle moves the line; an arc's
  middle changes its radius keeping its ends; a circle's centre moves it
  and its rim sets the radius. The solver gained "pins" for this
  (`SolvePin`: a point or radius held like a constraint).
- **Tap** a piece to select it (orange). A floating bar of finger-sized
  buttons (11 mm) appears beside it: **Line/Arc** (a line becomes an arc
  between the same ends, bowed to follow the stroke's ink, or a gentle bow
  if the ink was straight; an arc becomes a line; joins are kept, other
  constraints on it dropped), **Merge** (with the neighbour it meets end to
  end when they are one line, or arcs of one circle: this also undoes the
  collinear pair auto join makes; constraints on the outer ends and on the
  whole pieces carry over), **Free** (removes its constraints, keeps its
  joins) and **Delete** (a stroke left with no geometry goes too, or Clean
  up would bring the piece back). Also in the Sketch menu, with L, M and
  Del keys. Esc deselects.
- **Tap an accepted constraint's label** (K on) to delete that constraint.
- A merged piece stands for both strokes (`alsoStrokes` in the file):
  erasing either stroke erases it. Erasing is otherwise unchanged.
- Core: `edit` (handles, hit testing, `DragSession`, merge, toggle,
  constraint removal) and `action_bar`; the ink controller routes Select-tool
  input to them and makes each edit one undo step. Tests cover the drag of a
  rectangle corner, a line moved with its neighbours following, arc radius,
  circle rim and centre, merging lines (constraints carried over) and arcs,
  merges refused at corners, folds and tees, line to arc following ink and
  back, constraint removal and label hits, a pen drag as one undo step, a
  finger drag, tap-select with merge / toggle / delete and undo, deleting a
  constraint by its label, and the bar (placement, press/release across a
  re-layout).

Also fixed: a press on the ribbon or the bar was lost if Windows gave the
pointer id 0 (0 was used to mean "none").

### Splines (added at Frank's request)

Clean up still makes only lines, arcs and circles. A spline (a cubic
B-spline, open or closed) is made on request:

- **Shape cycle**: tap a selected piece again (or the first button on its
  bar, which says what it will become, or L, or Sketch > Selected piece >
  make it) to step it on: an open piece goes Line -> Arc -> Spline -> None,
  a closed one Circle -> Spline -> None. None takes the fit away and leaves
  the ink (Clean up of that stroke fits it again). The ends stay where they
  are, so joins hold; a tangent join stays (the spline is held tangent there).
- **One spline from several pieces**: lasso pieces joined end to end (say a
  freeform curve Clean up split into arcs and lines) and press "One spline"
  on the bar (or P). The chain becomes one spline, closed if the chain was,
  still joined (and tangent, where it was) to the rest at its two ends. Two
  splines that run into each other can also be merged.
- **Fit**: least squares to the stroke's ink beside the piece (its own shape
  if the ink is thin), with the ends pinned and, where joined smoothly, the
  end directions held. It uses the fewest control points (4 to 12) that are
  within tolerance and that one more would not noticeably improve, so a
  shaky line is smoothed rather than followed; a very light bending penalty
  on the control polygon keeps sparse spans calm.
- **Editing**: a selected spline shows its control polygon (dashed) and its
  control points as handles; drag one and the curve follows (one undo step).
  Its ends drag like other ends. In the solver its control points are
  variables; coincident and tangent constraints work at its ends; the other
  constraint types don't apply to splines.
- **File**: format version 3 adds `spline` (degree, closed, control points,
  knots); 1 and 2 still load (`docs/sketch-format.md`).
- Core: `spline` (knots, basis, evaluation, fit), the Spline primitive kind,
  `edit` (`shapeOptions`, `nextShape`, `setShape`, `chainToSpline`). Tests:
  knots and basis, a smooth S curve, a wobbly one smoothed, a closed spline
  round an ellipse, coincident + tangent ends solved, the shape cycle and
  back, a chain of arcs into one spline (joins and tangent kept), save/load
  as version 3, hit testing and handles, a control point drag with undo,
  tap-to-cycle and lasso-to-spline through the ink controller.

### Snapping while dragging (added at Frank's request)

Dragging a handle in the Select tool snaps within the same 3.5 mm (on the
glass) as auto join. Best first:

1. **Key points**: line, arc and spline ends, arc and circle centres, line
   middles (ends and centres win when about as near).
2. **Lining up** horizontally or vertically with a key point, shown with a
   dashed guide line.
3. **On a line or curve** (the nearest point on it).

Ends, circle and arc centres and spline control points snap themselves; a
line moved by its middle snaps whichever end lands nearer a target. A circle's
centre snaps to other centres, ends, middles and alignments. The marker says
what it found: a ring on an end, a ring with a dot on a centre, a triangle on
a middle, guides when lining up, a cross on a curve.

When the drag ends on a point, the join is added in the same undo step: point
on point is coincident (a centre on a line end is joined there), a centre on a
centre is concentric. Lining up and landing on a curve only position the
point (there is no point-on-curve constraint yet). A piece never snaps to
itself or to the pieces joined to it. Options > Snap (ribbon and menu, on by
default) turns it off. (Holding the barrel button used to suspend it; the
barrel button now means Select.) Core: `findSnap` and `DragSession::setSnap` / `snapConstraint`.

### Spline control points

Tap one of a selected spline's control points to pick it (it turns orange);
"Del point" on the bar (or Del) removes it and smooths the curve with one
fewer point, keeping the ends and their directions, so joins and tangents
hold. An open spline's end points are its joins and can't be removed, and a
spline keeps at least 4. "Add point" re-fits with one more control point and
keeps the shape (to a few hundredths of a millimetre; exactly when going from
4 to 5). Adding works from the bar rather than by tapping the curve, because
a tap on the selected curve already steps its shape on. Each is one undo step.

### Not yet

Dragging several pieces at once, typed dimensions, merging more than two
lines or arcs in one go, a point-on-curve constraint, and snapping to
intersections.

## Step 2b as built (so far)

Decisions (Frank's questions answered with defaults until he says
otherwise): a 1 s pause finishes a word, and there is a Done button; the
handwriting stays on screen until a guess is picked; typed text is 3.5 mm.

- **Text items** (core `text`): text, top-left anchor, height in mm, an
  optional attachment to a piece (a label), and the handwriting it came
  from. Drawn with DirectWrite at that height, so they zoom with the sketch.
  File format version 4 adds a `texts` array (versions 1 to 3 still load).
  Clear all takes text too; undo brings it back.
- **Text tool** (T, ribbon Tools > Text, Sketch menu): the pen writes text.
  Strokes are held, not added to the sketch, and drawn in blue. After a 1 s
  pause (or Done on the bar) they go to the recognizer; the bar then shows
  up to five guesses as buttons with the words on them, plus Keep ink and
  Cancel. Picking a guess (or Enter for the best one) makes a text item
  where it was written, at about the size it was written, keeping the ink.
  More writing after the guesses appear is read again after the next pause.
  Esc cancels. Leaving the tool takes the best guess, or keeps unread
  writing as ink.
- **Typing**: in the Text tool, a tap with nothing being written opens a
  text box there (a real Windows edit box, so the keyboard, Windows 11's pen
  writing into text boxes, and the touch keyboard all work); the app also
  asks Windows to show the touch keyboard (`InputPane::TryShow`). Enter or
  tapping elsewhere keeps it, Esc cancels. A tap on a text edits it.
  Shortcut keys are off while the box is open.
- **Labels**: a new text whose box is within 12 mm of a piece's end, middle
  or centre is attached to that point and moves with the piece; a dashed
  leader joins them when the text sits away from it.
- **Select tool**: tap a text to select it (dashed box); drag to move it
  (an attached label keeps its new offset); the bar has Edit, To ink (back to
  the handwriting) and Delete; Del deletes. Lasso some strokes and the bar
  offers "To text" (and Clean up): written-by-mistake ink becomes text, one
  undo step.
- **Recognizers** (`windows/src/text_input`): the app uses the Tablet PC
  recognizer (COM, synchronous, alternatives, and a "number" mode for
  dimensions later). The WinRT recognizer is built in too, run on a worker
  thread. Options > Handwriting test runs both (and the number mode) on the
  selected strokes, the writing in progress, or all un-cleaned-up strokes,
  and shows the guesses and timings with a Copy button: that is the trial on
  Frank's handwriting. First run on the desktop, a written "13": both
  recognizers read "13" first, in about 170 ms each; the "number" mode gave
  much the same list (still offering "1B"), so dimensions may need their own
  filtering of the guesses (keep only ones that parse as numbers).
- Tests (core, with a fake recognizer): text bounds and hits, save/load with
  ink and attachment, writing recognized after the pause and picked (size,
  place, undo, back to ink), more writing re-read, keep as ink / cancel /
  leaving the tool, tap for a text box and typed labels following their
  piece, edit and delete with undo, Select drag and delete, lassoed ink to
  text, clear all.

- **Fonts and sizes** (added at Frank's request): text items have a font,
  bold and italic as well as their height. A ribbon **Text** group has Font
  (a finger-sized list of installed fonts, each shown in itself, drawing
  fonts first), Size (the ISO lettering heights 1.8 to 20 mm, with points),
  Smaller, Bigger, Bold and Italic; the Font and Size buttons show the
  current font and height. They change the selected text (tapped, or several
  lassoed; one undo step), or what the text box is editing, or with nothing
  selected the style for new text. Written text keeps its height from the
  ink and takes the rest of the style; typed text takes all of it. The bar
  for a selected text has Font and Size too. Saved as optional `font`,
  `bold`, `italic` fields (still format version 4).

- **Dimensions** (part of step 4, brought forward at Frank's request): select
  a line and tap Dimension for its length, or an arc or circle for its
  radius. A finger-sized number pad takes the value (keys, the keyboard or
  touch keyboard, or the number written with the pen, read as a number).
  They are driving constraints (`distance`, `radius`): the solver fits the
  geometry to them and the rest of the shape follows; a value that can't be
  met with the other constraints is refused. A dimension can be driven
  (reference only, in brackets). Drawn as |<-- 40 mm -->| with extension
  lines, and . -- R10 mm -->) from the centre; the text is about 3 mm on
  the glass and always horizontal. Tap to select (Edit value, Driven,
  Delete), drag to move. File format version 5.
- **Dimensions between two pieces**: select a piece or tap one of its points
  (end, middle, centre), tap Dim to, then tap the second piece or point. What
  was picked decides the kind: two points a distance (straight, or
  horizontal / vertical only, the Axis button), a point and a line the
  distance across, near-parallel lines how far apart, other lines the angle
  (an arc with arrows, in degrees; Flip for the other angle). Constraint
  types `pairDistance` and `angle`, solved with both shapes; conflicts
  refused as before. Later: writing a dimension straight onto the sketch.

- **Full screen** (Frank): a View button (and F11) fills the monitor, over
  the taskbar, with no title bar or menu; the ribbon stays, and the button
  (now "Exit full") puts the window back as it was, maximised or not. Esc
  doesn't leave it. Not remembered between runs.

- **Barrel button = Select** (Frank): a pen stroke begun with the barrel
  button held is a Select-tool stroke whatever the tool (tap selects, drag
  a handle, lasso). If it selects something the Select tool stays so the
  floating bar works; the plain tip on empty space, or the selection
  emptying, goes back to the previous tool. The ribbon shows Select while
  the button is held over the screen. The eraser end still erases. Barrel
  no longer suspends snapping.

- **More constraints** (Frank): tangent (a line touching an arc or circle;
  two arcs or circles touching outside or inside), perpendicular, parallel,
  equal (length, radius) and symmetric (two points, or two like pieces,
  about a line; a new `symmetric` constraint with a third piece, the mirror
  line, which the solver holds still). Applied on purpose with **Constrain**
  (pick two pieces or points, choose from what fits, the same line twice
  for horizontal / vertical; refused if it can't be met; circles keep their
  size if they can); snapped to while dragging (a line end: level, upright,
  parallel, square, tangent to a circle, equal length; a circle's centre or
  rim: touching a line or circle, equal radius), added on release; and
  suggested after a drag (**Auto suggest**) or on request (**Suggest**),
  including touching tangents across shapes and points mirrored about a
  construction line.
- **Construction geometry**: a Tools toggle to draw it, a piece-bar toggle
  to switch pieces; thin, dashed, purple; constrainable and snappable; to be
  left out of profiles for Alibre. File format version 6.

- **Mirror** (Frank): select pieces, Mirror, tap a line. The copies are real
  pieces tied to the originals by symmetric constraints (ends, circle
  centres; equal radius for arcs and circles), as Alibre's sketch mirror
  does, so editing one side moves the other through the solver. Joins and
  mirror-proof constraints among the pieces are copied; points on the line
  are shared and held on it; a line along the mirror line isn't copied, so a
  half profile closes. Copies get mirrored ink. One undo step. Later, if
  wanted: a live mirror / "draw symmetric" mode (ink mirrored as you draw),
  and mirroring dimensions and text.

Not yet: picking writing out of a mixed sketch automatically (InkAnalyzer),
rotated text, and (Frank, later) a slider or spinner for the
text size alongside the size list.

## Step 2b plan: text

### Built-in libraries: yes, no third-party code needed

Windows has handwriting recognition built in, and all three of these work
from a desktop (Win32) program. Checked on the desktop on 29/11/2026 from an
ordinary desktop process: the English (US, UK, Australia, Canada, India)
recognizers are installed, and each API below loaded and listed them.

| API | What it gives | Use it for |
|---|---|---|
| `Windows.UI.Input.Inking.InkRecognizerContainer` (WinRT, via C++/WinRT) | Ink strokes in, text out, with a ranked list of alternatives and the strokes each word came from | Turning written text into text (the main path) |
| `Windows.UI.Input.Inking.Analysis.InkAnalyzer` (WinRT, Windows 10 1803+) | Sorts ink into writing and drawing, splits writing into lines and words with their bounding boxes and recognized text; also recognizes simple shapes | Later: picking out the writing in a mixed sketch automatically |
| Tablet PC `InkRecognizerContext` (COM, msinkaut) | Older, still shipped. Can be told to expect a number, digits or a word list ("factoids"), which makes short numbers much more reliable | Dimensions: "12.5", "R6", "Ø10", "M6x1" |

Recognition needs that language's handwriting feature installed (Settings >
Time & language > Language > options > Handwriting); English is there on
both machines that matter. The Lenovo should be checked the same way.

For typing, Windows does the work if we use a real text box (a Win32 EDIT
control): keyboard, IME, Windows 11's "write in text boxes with your pen",
and the touch keyboard (which also has a handwriting panel). The touch
keyboard can be brought up on demand with `InputPane::TryShow` through
`IInputPaneInterop::GetForWindow` (documented, Windows 10+).

### What a text item is (core, platform-free)

A new document item, kept beside the geometry:

- `TextItem { id, text, anchor (mm), heightMm, angleDeg, attachedTo
  (optional: primitive id and point), source strokes (optional) }`.
- Attached text is a label: it keeps its offset from the point it's
  attached to and moves when that piece moves, with a thin leader line
  when it is far from it.
- Saved as a `texts` array in a new file format version (4); older files
  still load.
- Drawn with DirectWrite at its height in mm (so it zooms with the sketch),
  hit tested by its box, dragged and deleted like other pieces, one undo
  step per change.
- Later, a dimension is a value plus the pieces it measures; its number is
  a text item with a "number" hint, and accepting it drives the geometry
  through the constraint solver.

### Three ways to enter text

1. **Write it** (Text tool, T, ribbon "Text"): what the pen writes in this
   tool is text, not sketch ink. A pause (about 1 s) or a tap on "Done"
   ends the word. The strokes go to the recognizer; the best guess is placed
   where the writing was, at the height of the writing, and up to five
   alternatives appear as finger-sized buttons under it (tap one to swap).
   The ink is kept hidden behind the text, as geometry keeps its ink, so
   "back to ink" can undo the recognition. Already-written strokes can also
   be lassoed and turned into text ("To text" on the bar).
2. **Type it**: in the Text tool, a tap where there is no ink (or "Edit" on
   a selected text) opens a small text box there; Enter or a tap elsewhere
   accepts, Esc cancels.
3. **On-screen keyboard**: the same text box. Windows 11 brings up the
   touch keyboard by itself when the box gets focus from a finger or pen; a
   "Keyboard" button on the bar brings it up explicitly. The touch
   keyboard's handwriting panel is a fourth way in for free.

### Platform split

- Core: `TextItem`, its file format, layout boxes and hit testing, which
  strokes make up one word (time and distance), attaching and leader lines,
  undo, and a `TextRecognizer` interface (strokes and a hint in, ranked
  candidates out). Tests use a fake recognizer.
- Windows: the recognizer over `InkRecognizerContainer` (strokes rebuilt
  from our points with `InkStrokeBuilder`), the COM recognizer for number
  hints, the EDIT box, `InputPane` for the touch keyboard, DirectWrite
  drawing.

### Order of work

1. A spike: recognize our own saved strokes with both recognizers from the
   app (C++/WinRT and COM), and measure speed and accuracy on Frank's
   handwriting, including short numbers with and without the number hint.
2. `TextItem` in core: model, file format v4, drawing, select, move,
   delete, undo.
3. Typing and the touch keyboard (the text box).
4. Writing with the Text tool, alternatives, "To text" for lassoed ink.
5. Labels: attaching text to a piece, leader lines, following it when it
   moves.
6. Later: automatic writing/drawing separation in Clean up (InkAnalyzer),
   then dimensions (step 2c or with step 3).

Questions for Frank: should a pause end a word, or only "Done"? Should
written text keep looking like the handwriting until accepted? Which text
height to use by default (proposed 3.5 mm, the usual drawing size)?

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
