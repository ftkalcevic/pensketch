# Findings

Notes from testing: pen report rates, pressure ranges, tilt behaviour, latency
and quirks, and later what maps cleanly into Alibre.

- [sketch-format.md](sketch-format.md): the JSON sketch file format.

## First pen test (28 November 2026)

Frank's first try of the step 1 app:

- Drawing works with the pen, with touch, and with the mouse.
- Pressure works: line width follows how hard the pen presses.
- Tilt: the readout shows "(none)", so this pen doesn't seem to report tilt.
  That's fine for diagram sketching, and nothing in the plan depends on tilt.
  The app keeps reading tilt in case a different pen is used later.

Not measured yet: the pressure range in practice, report rates (msg/s and
points/s from the readout), and latency.

## Second pen test: a sheet of shapes (28 November 2026)

Frank drew a sample sheet (`tests/data/frank_sample2.json`): a row of
rectangles, a row of circles, rectangles with a slot cut in the top,
rectangles with one chamfered corner, and some horizontal and vertical
lines. This is what real hand-drawn shapes look like, compared with the
synthetic test strokes:

- **Sides bow and dent** by 5 to 10% of their length, sometimes with a
  V-shaped dent in the middle. Sides are 3 to 13 degrees off horizontal or
  vertical.
- **Corners overshoot, fall short or cross.** Single-stroke rectangles
  often overlap at the starting corner by a few millimetres, or stop a few
  millimetres short of it. In a four-stroke rectangle the strokes cross
  past each other at the corners.
- **Rectangles are drawn in 1, 2 or 4 strokes**, for example the left side
  first and then the other three sides in one go.
- **Circles are lopsided** (up to 1.6 times as wide as tall), usually start
  with a lead-in from inside or outside, and overlap where they close.
- **Chamfers** are drawn as part of the outline, as a separate short stroke
  between two sides, or as a long line across the corner.
- **Pen hooks** at the start or end of a stroke are common: 1 to 4 mm ticks
  at any angle.

The first fitter explained the ink in detail, so all of this came out as
extra arcs and short lines. The reworked step 2 explains it as simply as it
can and joins strokes into shapes. Results row by row are in PLAN.md
("Step 2 as built"), and pictures before and after are in `images/`.
