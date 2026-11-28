#include "pensketch/pressure.h"
#include "testing.h"

using namespace pensketch;

TEST(Pressure, EndPoints) {
    PressureCurve c;
    c.minFraction = 0.2;
    c.gamma = 0.7;
    CHECK_NEAR(c.widthFactor(0.0), 0.2, 1e-12);
    CHECK_NEAR(c.widthFactor(1.0), 1.0, 1e-12);
}

TEST(Pressure, ClampsInput) {
    PressureCurve c;
    CHECK_NEAR(c.widthFactor(-1.0), c.widthFactor(0.0), 1e-12);
    CHECK_NEAR(c.widthFactor(3.0), 1.0, 1e-12);
}

TEST(Pressure, LinearWhenGammaIsOne) {
    PressureCurve c;
    c.minFraction = 0.0;
    c.gamma = 1.0;
    CHECK_NEAR(c.widthFactor(0.25), 0.25, 1e-12);
}

TEST(Pressure, SoftCurveRisesFaster) {
    PressureCurve soft{0.0, 0.5}, firm{0.0, 2.0};
    CHECK(soft.widthFactor(0.3) > 0.3);
    CHECK(firm.widthFactor(0.3) < 0.3);
}

TEST(Pressure, Monotonic) {
    PressureCurve c;
    double prev = -1;
    for (int i = 0; i <= 100; ++i) {
        const double w = c.widthFactor(i / 100.0);
        CHECK(w >= prev);
        prev = w;
    }
}

TEST(Pressure, BadGammaFallsBackToLinear) {
    PressureCurve c{0.0, 0.0};
    CHECK_NEAR(c.widthFactor(0.4), 0.4, 1e-12);
}
