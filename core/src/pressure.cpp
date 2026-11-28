#include "pensketch/pressure.h"

#include <algorithm>
#include <cmath>

namespace pensketch {

double PressureCurve::widthFactor(double pressure) const {
    const double p = std::clamp(pressure, 0.0, 1.0);
    const double g = gamma > 0.0 ? gamma : 1.0;
    const double minF = std::clamp(minFraction, 0.0, 1.0);
    return minF + (1.0 - minF) * std::pow(p, g);
}

}  // namespace pensketch
