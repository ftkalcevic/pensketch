// The 3D view's camera: orbits a target point (yaw about Z, pitch up from
// the XY plane), orthographic (true size: scale = px per mm) or perspective.
// Screen coordinates are pixels, y down, like the 2D view.
#pragma once

#include "pensketch/geometry.h"
#include "pensketch/math3d.h"

namespace pensketch {

struct Ray3 {
    Vec3 origin;
    Vec3 dir;  // unit
};

class Camera3D {
public:
    Vec3 target{0, 0, 0};
    double yaw = -kPi / 4;                // about Z; -45 degrees: looking from the front right
    double pitch = 0.6154797086703873;    // up from the XY plane (35.26 degrees: isometric)
    double distance = 400.0;              // eye to target (mm), for perspective
    double scale = 3.0;                   // px per mm at the target
    bool perspective = false;
    double fovDeg = 35.0;                 // vertical field of view (perspective)

    // The viewport: its centre (px) and height (px; for the perspective focal length).
    Vec2 centre{400, 300};
    double viewportHeight = 600;

    Vec3 eye() const;
    Vec3 forward() const;  // into the screen
    Vec3 right() const;    // screen +x
    Vec3 up() const;       // screen -y (up on the screen)

    struct Projected {
        Vec2 screen;
        double depth = 0;  // along forward from the eye; > 0 in front
    };
    Projected project(Vec3 p) const;
    // The ray through a screen point (perspective: from the eye; orthographic: parallel).
    Ray3 unproject(Vec2 screen) const;
    // The point on the plane through the target facing the viewer under a screen point.
    Vec3 pointAtTargetDepth(Vec2 screen) const;

    // Navigation (pixel deltas).
    void orbit(double dxPx, double dyPx);    // drag: turn about the target
    void pan(double dxPx, double dyPx);      // drag: the scene follows the pointer
    void zoomAbout(Vec2 screen, double factor);  // > 1 nearer; the point under `screen` stays put
    // Frames bounds (with a margin) in a viewport of the given size.
    void fit(const Box3& b, double widthPx, double heightPx);

    enum class StandardView { Iso, Front, Top, Right };
    void setView(StandardView v);

    // Keeps distance in step with scale (perspective agrees with orthographic at the target).
    void syncScaleAndDistance(bool fromScale);

private:
    double focal() const;  // perspective focal length in px
};

// A camera part way from a to b (t 0 gives a, 1 gives b): target and scale
// blended, yaw the short way round. The viewport and projection come from b.
Camera3D blendCameras(const Camera3D& a, const Camera3D& b, double t);
// Smooth start and stop for animations: 0 -> 0, 1 -> 1, flat at both ends.
double easeInOut(double t);

}  // namespace pensketch
