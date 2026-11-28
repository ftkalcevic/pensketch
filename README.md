# PenSketch

A proof of concept for sketching mechanical designs with a pen on Windows 11
and carrying the sketch into Alibre Design.

- **Core** (`core/`): portable C++17, no Windows code. Strokes, pen input
  handling, undo, eraser, smoothing, the JSON sketch format.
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

## Layout

| Folder | What |
|---|---|
| `core\` | Portable library (`pensketch_core`) |
| `tests\` | Core unit tests (`pensketch_tests`) |
| `windows\` | The Win32 app (`pensketch.exe`) |
| `docs\` | Findings and the sketch file format |
