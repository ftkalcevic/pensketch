#include "pensketch/touch_sizes.h"

#include <algorithm>

namespace pensketch {

LabelSizes labelSizes(double pxPerMm, const ViewTransform& view, const TouchSizes& s) {
    LabelSizes out;
    const double ppm = pxPerMm > 0 ? pxPerMm : 96.0 / 25.4;
    out.suggestionRadiusPx = std::max(0.5 * s.minLabelPx, 0.5 * s.suggestionLabelMm * ppm);
    out.constraintRadiusPx = std::max(0.35 * s.minLabelPx, 0.5 * s.constraintLabelMm * ppm);
    const double tapRadiusPx = std::max(out.suggestionRadiusPx, 0.5 * s.suggestionTapMm * ppm);
    out.suggestionRadiusDocMm = view.lengthToDocument(out.suggestionRadiusPx);
    out.tapRadiusDocMm = view.lengthToDocument(tapRadiusPx);
    return out;
}

}  // namespace pensketch
