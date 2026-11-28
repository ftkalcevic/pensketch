// Maps raw pen pressure (0..1) to a stroke width factor.
#pragma once

namespace pensketch {

struct PressureCurve {
    // Width at zero pressure, as a fraction of the full width.
    double minFraction = 0.25;
    // Shape: 1 = linear, < 1 = gets wide quickly (soft), > 1 = needs a firm press.
    double gamma = 0.7;

    // Width factor in [minFraction, 1] for a pressure in [0, 1] (clamped).
    double widthFactor(double pressure) const;
};

}  // namespace pensketch
