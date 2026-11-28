// Sizes for things you tap, in millimetres on the glass, turned into screen
// pixels and document millimetres. The platform layer says how many screen
// pixels make a millimetre (from the monitor's physical size where it can).
#pragma once

#include "pensketch/view_transform.h"

namespace pensketch {

struct TouchSizes {
    double suggestionLabelMm = 8.5;  // a suggestion label you toggle with a finger
    double suggestionTapMm = 11.0;   // its touch target (Microsoft suggests 9 mm or more)
    double constraintLabelMm = 5.0;  // accepted-constraint labels (K): read, not tapped
    double minLabelPx = 18.0;        // never smaller than this many pixels
};

struct LabelSizes {
    double suggestionRadiusPx = 0;
    double constraintRadiusPx = 0;
    double suggestionRadiusDocMm = 0;  // for placing labels apart, in the document
    double tapRadiusDocMm = 0;         // how near a tap must be, in the document
};

// pxPerMm: screen pixels per millimetre on the glass. The view gives the zoom.
LabelSizes labelSizes(double pxPerMm, const ViewTransform& view, const TouchSizes& sizes = {});

}  // namespace pensketch
