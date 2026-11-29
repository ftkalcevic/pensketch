# PenSketch

![Made by AI](docs/made-by-ai.png)

A proof of concept for sketching mechanical designs with a pen on Windows 11
and carrying the sketch into Alibre Design. 

Starting with a 2d sketch program, hopefully we'll move into the '3rd Dimension" in the future.

- **Core** (`core/`): portable C++17, no Windows code. Strokes, pen input
  handling, undo, eraser, smoothing, fitting ink to lines, arcs and circles,
  constraint suggestions and a small constraint solver, the JSON sketch format.
- **Windows app** (`windows/`): Win32, the Pointer API and Direct2D.
- **Tests** (`tests/`): unit tests for everything in the core.

The plan, the architecture and build steps are in [PLAN.md](PLAN.md). The
planning discussion is in [discussion.md](discussion.md).

## Build (Visual Studio 2022)

```
cmake --preset vs2022-x64
cmake --build --preset vs2022-x64-debug
ctest --preset vs2022-x64-debug
build\vs2022-x64\windows\Debug\pensketch.exe
```

## Using it on a tablet

Everything can be done with the pen or a finger, with no keyboard: a ribbon
of large buttons runs along the top (File, Edit, Tools, Sketch, View,
Options). The pen draws; one finger pans and two fingers pinch to zoom
(unless "Fingers draw" is on). The Erase tool lets the pen tip, a finger or
the mouse erase, for pens without an eraser end. The menus and keyboard
shortcuts still work.

## Layout

| Folder | What |
|---|---|
| `core\` | Portable library (`pensketch_core`) |
| `tests\` | Core unit tests (`pensketch_tests`) |
| `windows\` | The Win32 app (`pensketch.exe`) |
| `docs\` | Findings and the sketch file format |
