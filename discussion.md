# Planning discussion, 28 November 2026

The planning thread between Frank and Claude, copied word for word. Times are Sydney time (UTC+11).

---

**Frank** (11:01 AM)

Started this thread from a suggestion.

---

**Claude** (11:01 AM)

I read the existing PLAN.md in pensample. It's a solid plan for pen and ink experiments on Windows and Android, but it stops at drawing strokes. It doesn't yet cover the part you actually care about, which is getting from a sketch of something like the robot joint into Alibre. I also noticed your computer has an Alibre connection that can create parts, sketches, extrudes and assembly constraints, so pushing results straight into Alibre looks possible.

Before I draft a 2 to 4 step plan, a few questions:

1. **What should "sketch to CAD" mean for you?** For example: (a) rough 2D profiles that become clean, constrained Alibre sketches you then extrude; (b) a layout sketch of the whole assembly (motor, gearbox, bearings, shaft) that becomes an Alibre assembly with placeholder parts; or (c) mostly a thinking space, where you design by hand and only key dimensions carry over.
2. **Which device matters first?** Is the Lenovo on Windows 11 the main one, since Alibre runs there? Is the Galaxy Tab still in scope?
3. **Do you want to pick standard parts while sketching?** For instance, choosing a 6802 bearing or a NEMA 17 motor from a library, instead of drawing them.
4. **How much do you want to build yourself versus use existing tools?** Is the C++ Win32 approach in the plan a firm choice, or are you open to whatever gets you to a working workflow fastest?

Short answers are fine. I'll turn them into the plan.

---

**Frank** (11:07 AM)

#2 win 11.  Alibre can run there, but i need to swap licenses between this desktop and the lenovo convertible.  
#4 Win C++
#3 will depend on #1
#1 this project will be a proof of concept of what is possible.  Initially we will focus on sketch, identifying what can import into alibre.  I'd like a program that will understand my intent, but that is a little unrealistic.  We need someway to do that, but still remain simple free form sketching.

---

**Claude** (11:08 AM)

Thanks, that's enough to draft. Here's a 4-step plan for the proof of concept. One idea runs through it: the ink stays free-form, and you only turn it into geometry when you ask for it. That way you sketch naturally and choose when to show your intent.

**1. Sketch app basics (Windows only).** A C++ Win32 app with pressure ink, the eraser end, undo, and save/load of strokes as JSON. This is milestones 1 and 2 from the existing PLAN.md, without the Android side for now.

**2. Ink to geometry on request.** Select some strokes, or tap "clean up", and the app fits them to lines, arcs and circles. It also suggests constraints it can see, such as horizontal, perpendicular, tangent, concentric or equal length, and you accept or ignore them. The raw ink stays underneath so you can toggle back.

**3. Find out what Alibre can import.** Two routes, compared side by side:
- **DXF export.** This works on the Lenovo with no Alibre licence; you import the file on the desktop.
- **Direct creation through Alibre's API.** This makes constrained, dimensioned sketches, using the Alibre connection on your desktop.

I'll write down what survives each route (geometry, constraints, dimensions) in `docs\`. This step decides how the rest of the pipeline is built.

**4. A light layer for intent.** A few simple cues that keep sketching free-form:
- Handwritten numbers next to a line become dimensions (Windows handwriting recognition).
- The barrel button draws construction lines.
- A small mark sets a centre or axis.

These map onto Alibre dimensions and constraints. Standard parts like bearings and motors get decided after this, as you said.

The licence swap means the Lenovo shouldn't need Alibre. You sketch there, export a file, and import it on the desktop. Does this match what you had in mind? Tell me anything to add, drop or reorder, and I'll update PLAN.md before starting step 1.

---

**Frank** (11:09 AM)

#3 will be direct through the API.  We've done this together on to other projects.

---

**Claude** (11:09 AM)

Got it, I've dropped DXF from step 3. Here's the revised step:

**3. Into Alibre through the API.** On the desktop, read the saved sketch JSON and build it in Alibre as real sketches, using the same Alibre API approach as your other projects. Each step adds more: geometry first, then constraints, then dimensions. I'll record in `docs\` what maps cleanly and what doesn't.

This also handles the licence swap. You sketch on the Lenovo, and the JSON file is the hand-off to the desktop.

Steps 1, 2 and 4 stay the same. If that's everything, say go and I'll rewrite PLAN.md around this plan and start step 1, the Win32 sketch app.

---

**Frank** (11:10 AM)

Also ensure any implementation clearly separates the UI/pen hardware specific components from the application, to keep the software portable in the future.

---

**Claude** (11:10 AM)

Added. It'll be a rule that applies to the whole plan, with three layers:

- **Core (portable C++, with no Windows headers).** Holds the stroke and point model, fitting ink to geometry, constraint suggestions, intent cues, undo, and the JSON format. It's a static library that builds and tests on its own.
- **Platform layer (Windows).** Win32 pointer input is turned into neutral pen events (position, pressure, tilt, buttons, hover). Direct2D drawing sits behind a small renderer interface. Nothing here knows about geometry.
- **Alibre bridge.** It takes the core's sketch model and turns it into Alibre API calls, kept apart from both of the above.

Porting to another device later would mean rewriting only the platform layer. Say go when you're happy and I'll write all of this into PLAN.md and start step 1.

---

**Frank** (11:18 AM)

What algorithms are available to help convert what I have done into 3d models?  Can lines drawn in 2d, be interpretted as a 3d box?  Similar for a cylinder?

---

**Claude** (11:18 AM)

Yes to both, as long as you draw them the usual way (a 3D-looking view like isometric, rather than a flat plan). Turning a line drawing into a 3D shape is a well-studied problem, and boxes and cylinders are the easiest cases. Here's how each works and the main families of algorithms.

**Box.** Three edges meeting at a corner (a "Y" junction) give three directions on the page. If you assume those edges are at right angles in 3D, which is true for most mechanical parts, the three page directions fix the 3D axes and the viewing angle. The edge lengths along each axis then give width, depth and height. The other edges confirm the result, or flag that the shape isn't a box.

**Cylinder.** Two ellipses joined by two straight side lines. How squashed the ellipse is (minor axis divided by major axis) gives the tilt of the cylinder's axis, the major axis gives the diameter, and the side lines give the length. A single ellipse with a centreline works the same way for a shaft or bearing.

In Alibre, both become features rather than meshes: a box is a rectangle sketch plus an extrude, and a cylinder is a circle plus an extrude, or a revolve. Your Alibre API work already covers that.

**The main families of algorithms:**
1. **Gesture-based primitives**, starting from Zeleznik's SKETCH system (1996). A few lines in a known pattern create a box, cylinder or similar shape. This is simple and reliable, and the best fit for a proof of concept.
2. **Reconstruction by optimisation**, e.g. Lipson and Shpitalni. The program finds the 3D shape whose edges best satisfy regularities (parallel, perpendicular, symmetric, equal length) while matching the drawing. It handles whole parts like brackets with steps and holes, not just single primitives. It's harder, but it's a known recipe.
3. **Line labelling** (Huffman-Clowes and later work). It decides whether each line is a convex edge, a concave edge or an outline, which helps with the hidden-line and depth ambiguity.
4. **Profile plus operation.** You draw a 2D profile, then a stroke that means extrude or revolve. Sketch2CAD and Free2CAD (2020 and 2022) do this, with machine learning to work out the operation. This matches how CAD works and gives Alibre the cleanest result. A half-profile drawn against a centreline, then revolved, is a very natural way to draw shafts, spacers and bearing seats.

The catch is that a single 2D view is always ambiguous. The program has to assume things, such as right angles, parallel lines and a roughly isometric view. That suits mechanical parts, but freehand drawing will sometimes fool it, so a quick "is this what you meant?" preview matters.

My suggestion is to add an optional **step 5: 3D from sketches**. It would start with boxes and cylinders from isometric views, plus extrude and revolve gestures on 2D profiles, then try optimisation if those work well. Like the rest of the geometry work, it would live in the portable core. Should I add it to the plan?

---

**Frank** (3:51 PM)

Lets start with step #1, "Sketch app basics (windows only), in D:\Projects\pen\pensample.  Also save this discussion verbatim in a discussion.md file. Create tests for each non-ui functionality.

Do you have access to visual studio 2022 to compile?
