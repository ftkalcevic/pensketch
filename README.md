# PenSketch

![Made by AI](docs/made-by-ai.png)

A proof of concept for sketching mechanical designs with a pen on Windows 11
and carrying the sketch into Alibre Design. 

It opens in a 3D workspace: the origin planes, solids and sketches in 3D.
Every 2D sketch lives on a plane (an origin plane, a flat face of the part,
or the screen for free ink); in sketch mode the view looks straight at the
plane and all the 2D tools work on it. Extrude and Cut turn a sketch's closed
shapes into the part, through OpenCASCADE, drawn with Direct3D 11. Boxes,
extruded outlines and cylinders drawn freehand in any turned view are read
against that view's axes and become sketches and extrudes. Freeform ink can
go straight to splines (Spline), and "To spline" on a cleaned-up piece goes
back to the stroke's ink. While 3D clean up's suggestions wait, they are drawn
as true 3D wireframes through the live camera, with the ink lifted onto their
edges, so you can turn the view to see where the part will land; the lifted
ink can be kept in 3D with the feature.

- **Core** (`core/`): portable C++17, no Windows code. Strokes, pen input
  handling, undo, eraser, smoothing, fitting ink to lines, arcs and circles,
  constraint suggestions and a small constraint solver, the JSON format, and
  the 3D model: planes, the design, picking, the camera, solids, 3D clean up.
- **Windows app** (`windows/`): Win32, the Pointer API and Direct2D.
- **Kernel** (`kernel/`): the geometry kernel behind `core`'s `kernel.h`:
  OpenCASCADE (prisms, fuse and cut, face tags through the history,
  meshing). Without `PENSKETCH_WITH_OCCT` the simple kernel in `core` is
  used: plain extrudes only, no cuts.
- **Tests** (`tests/`): unit tests for everything in the core.

The plan, the architecture and build steps are in [PLAN.md](PLAN.md). The
planning discussion is in [discussion.md](discussion.md).

## Build (Visual Studio 2022)

The normal build has OpenCASCADE, through vcpkg (`VCPKG_ROOT` if set, else
Visual Studio 2022's own vcpkg is found by itself). The first configure builds
OCCT, which takes about 30 minutes; its DLLs are copied next to the program.

```
cmake --preset vs2022-x64-occt
cmake --build --preset vs2022-x64-occt-debug
ctest --preset vs2022-x64-occt-debug
build\vs2022-x64-occt\windows\Debug\pensketch.exe
```

Without OpenCASCADE (the simple kernel: plain extrudes, no cuts):
`cmake --preset vs2022-x64`, `cmake --build --preset vs2022-x64-debug`. An
installed OCCT also works: `-DPENSKETCH_WITH_OCCT=ON -DOpenCASCADE_DIR=<OCCT>/cmake`.
Help > About says which kernel was built in.

## User guide

[docs/help.html](docs/help.html) describes everything: the ribbon, the
floating bars, menus and keys, clean up, editing, splines, snapping and text.
In the app, the **Help** button on the ribbon (or F1) opens it in your browser.

GitHub shows `.html` files as source rather than as a page. To read the guide
online, GitHub Pages has to be switched on for this repository (Settings >
Pages > Deploy from a branch: `master`, folder `/docs`); it is then at
<https://ftkalcevic.github.io/pensketch/help.html>, which is also where the
app looks if it can't find a local copy.

## Using it on a tablet

Everything can be done with the pen or a finger, with no keyboard: a ribbon
of large buttons runs along the top. In the 3D workspace, tap a plane or face
(or a row of the model tree), then Sketch; one finger turns the view and two
move and zoom; a pen stroke is free ink. In sketch mode the pen draws, one
finger pans and two fingers pinch to zoom (unless "Fingers draw" is on);
Finish sketch goes back to 3D. Every ribbon button has a tooltip (hover
with the pen or mouse, or hold a finger on it), and greyed-out ones say why. The Erase tool lets the pen tip, a finger or
the mouse erase, for pens without an eraser end. The menus and keyboard
shortcuts still work.

## Layout

| Folder | What |
|---|---|
| `core\` | Portable library (`pensketch_core`) |
| `tests\` | Core unit tests (`pensketch_tests`) |
| `kernel\` | Geometry kernel (`pensketch_kernel`): OpenCASCADE, or the simple one |
| `windows\` | The Win32 app (`pensketch.exe`) |
| `docs\` | Findings and the sketch file format |
