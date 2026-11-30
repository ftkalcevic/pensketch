// 3D features: modelling steps built from sketches, in order, into the
// part (milestone 2: Extrude and Cut). Portable: plain data; regenerate.h
// builds them through the geometry kernel.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "pensketch/geometry.h"
#include "pensketch/primitive.h"

namespace pensketch {

using SketchId = std::uint64_t;
using FeatureId = std::uint64_t;

enum class FeatureKind : std::uint8_t {
    Extrude,  // adds material (joined to the part)
    Cut,      // takes material away
};

enum class DepthType : std::uint8_t {
    Blind,       // `depth` from the sketch plane
    Symmetric,   // `depth` in all, half each side of the sketch plane
    ThroughAll,  // cuts: right through the part
};

// Which face a feature made, so a face can be found again after the model is
// rebuilt (sketches on faces hang on to it).
enum class FaceRole : std::uint8_t {
    StartCap,  // the face on the sketch plane side (at the start of the extrusion)
    EndCap,    // the far face
    Side,      // swept by sketch piece `primitive`
};
struct FaceTag {
    FeatureId feature = 0;
    FaceRole role = FaceRole::Side;
    PrimitiveId primitive = 0;  // Side: the sketch piece
    int index = 0;              // a cap: which region; a side: which time that piece appears
    bool operator==(const FaceTag& o) const {
        return feature == o.feature && role == o.role && primitive == o.primitive && index == o.index;
    }
    bool operator!=(const FaceTag& o) const { return !(*this == o); }
};

struct Feature {
    FeatureId id = 0;
    FeatureKind kind = FeatureKind::Extrude;
    std::string name;  // "Extrude 1"
    SketchId sketch = 0;
    // The closed regions of the sketch used: a point inside each (sketch mm).
    // The regions are found again from the sketch on every rebuild, so the
    // feature follows when the sketch is edited.
    std::vector<Vec2> regions;
    DepthType depthType = DepthType::Blind;
    double depth = 10.0;   // mm
    bool flipped = false;  // extrudes go along the plane's normal, cuts against it; flipped is the other way

    bool operator==(const Feature& o) const {
        return id == o.id && kind == o.kind && name == o.name && sketch == o.sketch && regions == o.regions &&
               depthType == o.depthType && depth == o.depth && flipped == o.flipped;
    }
    bool operator!=(const Feature& o) const { return !(*this == o); }
};

const char* featureKindName(FeatureKind k);  // "extrude", "cut"
const char* depthTypeName(DepthType d);      // "blind", "symmetric", "throughAll"
const char* faceRoleName(FaceRole r);        // "startCap", "endCap", "side"

}  // namespace pensketch
