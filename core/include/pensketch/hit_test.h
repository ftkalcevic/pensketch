// Hit testing between an eraser (a circle swept along a segment) and strokes.
#pragma once

#include <vector>

#include "pensketch/document.h"
#include "pensketch/pressure.h"

namespace pensketch {

// True when a circle of radius eraserRadiusMm swept from a to b touches the
// stroke's inked area (its centre line widened by the local half-width).
bool eraserHitsStroke(const Stroke& stroke, Vec2 a, Vec2 b, double eraserRadiusMm,
                      const PressureCurve& curve);

// Ids of all strokes in the document the swept eraser touches, in document order.
std::vector<StrokeId> strokesHitByEraser(const Document& doc, Vec2 a, Vec2 b,
                                         double eraserRadiusMm, const PressureCurve& curve);

// True when the swept eraser touches a fitted line, arc or circle.
bool eraserHitsPrimitive(const Primitive& prim, Vec2 a, Vec2 b, double eraserRadiusMm);

// Even-odd point in polygon test (the polygon is closed implicitly).
bool pointInPolygon(Vec2 p, const std::vector<Vec2>& polygon);

// Strokes with at least `fraction` of their points inside the lasso, in document order.
std::vector<StrokeId> strokesInLasso(const Document& doc, const std::vector<Vec2>& lasso,
                                     double fraction = 0.75);

// The stroke whose ink is nearest to p, if within maxDistMm.
StrokeId nearestStroke(const Document& doc, Vec2 p, double maxDistMm, const PressureCurve& curve);

}  // namespace pensketch
