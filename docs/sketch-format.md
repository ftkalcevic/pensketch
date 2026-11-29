# Sketch file format (version 6)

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
| `geometry[].type` | `line`, `arc`, `circle` or (version 3) `spline` |
| `start`, `end`, `centre` | `[x, y]` in mm, same frame as the strokes (y down) |
| `ccw` | Arcs: true when the arc runs from start to end with increasing angle, measured with `atan2(y, x)` in this y-down frame. Flipping y for a CAD frame flips the direction |
| `stroke` | Id of the stroke it was fitted from |
| `alsoStrokes` | Optional: other strokes it also stands for, after pieces drawn in different strokes were merged. Erasing any of them erases it |
| `construction` | Optional, true for construction geometry (step 4) |
| `constraints[].type` | `coincident`, `horizontal`, `vertical`, `parallel`, `perpendicular`, `tangent`, `concentric`, `equalLength`, `equalRadius` |
| `p1`, `p2` | Geometry ids. Single-item constraints (horizontal, vertical) have no `p2` |
| `ref1`, `ref2` | For coincident and tangent: which point, `start`, `end` or `centre` |

Constraints that refer to missing geometry are dropped on load. Geometry
coordinates are rounded to 0.0001 mm.

## Solids (version 7)

Version 7 adds an optional `solids` array: the 3D bodies (world mm, Z up),
written only when there are some.

```json
 "solids": [
  {"id": 1, "type": "polyhedron", "vertices": [[0,0,0],[80,0,0],[80,50,0],[0,50,0],[0,0,10],[80,0,10],[80,50,10],[0,50,10]],
   "faces": [[3,2,1,0],[4,5,6,7],[0,1,5,4],[1,2,6,5],[2,3,7,6],[3,0,4,7]]},
  {"id": 2, "type": "cylinder", "base": [22,25,10], "axis": [0,0,1], "radius": 12, "height": 20}
 ]
```

| Field | Meaning |
|---|---|
| `type` | `polyhedron` (planar faces) or `cylinder`. Readers skip types they don't know |
| `vertices`, `faces` | Polyhedron: corner positions, and each face as corner indices, counter-clockwise seen from outside (planar, convex for now) |
| `base`, `axis`, `radius`, `height` | Cylinder: the centre of one end, the unit direction to the other end, and its size |
| `strokes[].solid` | Optional: the id of the solid 3D clean up read this stroke into (it is shown faded and not read again) |

## More constraints and construction (version 6)

Version 6 adds:

| Field | Meaning |
|---|---|
| `strokes[].construction` | Optional, true for a stroke drawn as construction (its geometry is construction geometry) |
| `geometry[].construction` | Optional, true for construction geometry: guides (centre lines, mirror lines), not part of the outline |
| `symmetric` constraint | `p1` / `ref1` and `p2` / `ref2` are two points (`start`, `end`, `centre`) that mirror each other about the line `p3`. Two lines made symmetric are two of these (end to end); two arcs or circles are their centres plus `equalRadius` |
| `p3` | The mirror line of a `symmetric` constraint |
| `tangent` touching | `ref1` / `ref2` of `whole` (a line) and `centre` (an arc or circle): the line touches the arc's or circle's full circle. Both `centre` on two arcs or circles: they touch; `"inside": true` when one is inside the other (centres the difference of the radii apart, else the sum) |

Older files load unchanged. Readers before version 6 reject these files.

## Dimensions (version 5)

Version 5 adds two constraint types, `distance` (a line's length; `p1` is
the line) and `radius` (an arc's or circle's; `p1`), with:

| Field | Meaning |
|---|---|
| `value` | The size in mm |
| `driven` | Optional, true for a reference dimension (shown, not held) |
| `offset` | Where it is drawn: for a distance `[d, 0]`, the dimension line's offset from the line in mm (positive to the left of start to end, which is below it on screen for a line drawn left to right); for a radius, the direction from the centre to the leader's end |

Dimensions between two pieces (also version 5) are `pairDistance` and
`angle`, with `p1` and `p2` the two
pieces and the fields above, plus:

| Field | Meaning |
|---|---|
| `ref1`, `ref2` | `pairDistance` only: what was picked on each piece: `start`, `end`, `centre` (a centre, or a line's middle), or `whole` (the line itself, measured to straight across). An arc or circle is always a point |
| `axis` | `pairDistance` between two points only, optional: `horizontal` or `vertical` for the distance along that axis; absent means straight |
| `supplement` | `angle` only, optional: true for the other angle (180 minus the angle between the lines' arms running away from where they meet) |
| `value` | mm, or degrees for an angle (more than 0, less than 180) |
| `offset` | Where it is drawn: two points: `[d, 0]`, the dimension line's offset to the left of first to second (or, for horizontal / vertical, from the first point's y / x); parallel lines: `[s, 0]`, how far along the first line it sits; a point from a line: unused; an angle: `[r, 0]`, the arc's radius |

## Text (version 4)

Version 4 adds an optional `texts` array:

```json
{"id": 1, "text": "Shaft", "at": [20, -6], "height": 3.5, "font": "Arial", "bold": true,
 "attachedTo": {"p": 3, "ref": "centre", "offset": [0, -6]}, "ink": [ /* strokes, as in "strokes" */ ]}
```

| Field | Meaning |
|---|---|
| `text` | UTF-8, one line |
| `at` | Top-left of the text, mm (y down). For an attached label, where it was last placed; the label really sits at its piece's point plus `offset` |
| `height` | Line height in mm (the font size is 0.78 of it) |
| `font`, `bold`, `italic` | Optional; default Segoe UI, not bold, not italic |
| `attachedTo` | Optional: the piece (`p`), which point (`ref`) and the offset to the text |
| `ink` | Optional: the handwriting it was recognized from |

## Splines (version 3)

Version 3 adds the `spline` geometry type: a cubic B-spline. Version 1 and 2
files still load.

```json
{"id": 9, "type": "spline", "degree": 3, "closed": false,
 "control": [[0, 0], [10, 8], [25, -6], [40, 4], [50, 0]],
 "knots": [0, 0, 0, 0, 0.5, 1, 1, 1, 1], "stroke": 5}
```

| Field | Meaning |
|---|---|
| `degree` | Always 3 |
| `closed` | false: open and clamped, so the curve starts on the first control point and ends on the last (these are its `start` and `end` for constraints). true: periodic, a closed loop with no ends |
| `control` | Control points, `[x, y]` in mm; at least 4 |
| `knots` | Written for other programs: uniform, normalised to 0..1. Open: n + 4 knots, the first and last four repeated (clamped). Closed: n + 7 uniformly spaced knots, (j - 3) / n for j = 0 .. n + 6. Readers here recompute them from the control points |

Splines are only made on request (a piece's shape cycle, or several pieces
joined into one); Clean up makes lines, arcs and circles. For constraints a
spline has a start and an end (open only); `coincident` and `tangent` apply
there, other constraint types don't apply to splines.

Dimensions will be added in a later step.
