# Sketch file format (version 1)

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

Later steps will add fitted geometry, constraints and dimensions as new
top-level fields, keeping the raw strokes.
