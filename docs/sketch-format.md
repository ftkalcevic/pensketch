# Sketch file format (version 2)

PenSketch saves sketches as UTF-8 JSON. The file is also the hand-off from the
sketching machine to the Alibre machine, so it is versioned and documented here.

```json
{
 "format": "pensketch",
 "version": 1,
 "units": {"length": "mm", "time": "ms", "angle": "deg"},
 "pointFields": ["x", "y", "t", "pressure", "tiltX", "tiltY"],
 "strokes": [
  {
   "id": 1,
   "width": 0.6,
   "color": "#1f1f24",
   "points": [[12.5, 40.25, 0, 0.42, 10, -3], [12.9, 40.3, 4.17, 0.47, 10, -3]]
  }
 ]
}
```

| Field | Meaning |
|---|---|
| `format` | Always `"pensketch"` |
| `version` | Format version. Readers reject versions newer than they know |
| `units` | Lengths in millimetres at true size, times in milliseconds, angles in degrees |
| `pointFields` | The order of the values in each point. Readers map by name, so fields can be added or reordered later. `x` and `y` are required; missing fields take defaults (t 0, pressure 0.5, tilt 0) |
| `strokes` | In drawing order |
| `id` | Whole number, unique in the file. Missing or repeated ids are renumbered on load |
| `width` | Nominal width in mm at full pressure |
| `color` | `#rrggbb` or `#rrggbbaa` |
| `points[].t` | Milliseconds since the stroke started |
| `points[].pressure` | 0 to 1 |
| `points[].tiltX`, `tiltY` | Degrees from upright, -90 to 90 |

Coordinates are screen-style: x to the right, y **down**. Convert to a y-up CAD
frame (y = -y) when building geometry in Alibre.

Values are rounded on save: positions to 0.001 mm, times to 0.01 ms, pressure
to 0.0001 and tilt to 0.01 degrees.

## Geometry and constraints (version 2)

Version 2 adds two optional arrays. Version 1 files (strokes only) still load.

```json
 "geometry": [
  {"id": 1, "type": "line", "start": [0, 0], "end": [40, 0], "stroke": 3},
  {"id": 2, "type": "arc", "start": [40, 0], "end": [40, 20], "centre": [40, 10], "radius": 10, "ccw": true, "stroke": 3},
  {"id": 3, "type": "circle", "centre": [80, 10], "radius": 6, "stroke": 4}
 ],
 "constraints": [
  {"id": 1, "type": "coincident", "p1": 1, "ref1": "end", "p2": 2, "ref2": "start"},
  {"id": 2, "type": "horizontal", "p1": 1},
  {"id": 3, "type": "tangent", "p1": 1, "ref1": "end", "p2": 2, "ref2": "start"}
 ]
```

| Field | Meaning |
|---|---|
| `geometry[].type` | `line`, `arc` or `circle` |
| `start`, `end`, `centre` | `[x, y]` in mm, same frame as the strokes (y down) |
| `ccw` | Arcs: true when the arc runs from start to end with increasing angle, measured with `atan2(y, x)` in this y-down frame. Flipping y for a CAD frame flips the direction |
| `stroke` | Id of the stroke it was fitted from |
| `construction` | Optional, true for construction geometry (step 4) |
| `constraints[].type` | `coincident`, `horizontal`, `vertical`, `parallel`, `perpendicular`, `tangent`, `concentric`, `equalLength`, `equalRadius` |
| `p1`, `p2` | Geometry ids. Single-item constraints (horizontal, vertical) have no `p2` |
| `ref1`, `ref2` | For coincident and tangent: which point, `start`, `end` or `centre` |

Constraints that refer to missing geometry are dropped on load. Geometry
coordinates are rounded to 0.0001 mm.

Dimensions will be added in a later step.
