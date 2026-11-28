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

}  // namespace pensketch
