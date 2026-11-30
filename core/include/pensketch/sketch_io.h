// Saving and loading sketches as JSON. This file is also the hand-off from
// the Lenovo (sketching) to the desktop (Alibre), so the format is
// documented in docs/sketch-format.md and versioned.
#pragma once

#include <filesystem>
#include <stdexcept>
#include <string>

#include "pensketch/design.h"
#include "pensketch/document.h"
#include "pensketch/json.h"

namespace pensketch {

constexpr const char* kSketchFormatName = "pensketch";
// The file version: 10 3D ink kept with features; 9 features (extrude, cut) and planes on faces; 8 the 3D
// workspace (planes, sketches on planes, solids, camera); 7 solids (3D); 6 symmetric, touching tangents, construction; 5
// dimensions; 4 text; 3 splines; 2 geometry and constraints; older still load.
constexpr int kSketchFormatVersion = 10;
// One sketch on its own (no planes): what files were up to version 7, and
// what each sketch's "content" is inside a version 8 file.
constexpr int kSingleSketchFormatVersion = 7;

class SketchFormatError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// ---- One sketch (version 7 and older) ----
json::Value documentToJson(const Document& doc);
// Throws SketchFormatError when the JSON is not a sketch this version reads.
Document documentFromJson(const json::Value& v);

std::string saveToString(const Document& doc);
Document loadFromString(const std::string& text);  // throws SketchFormatError

// File helpers. Throw SketchFormatError (bad content) or std::runtime_error
// (cannot read or write the file). Saving writes a temporary file then
// renames it, so a failed save never destroys the previous file.
void saveToFile(const Document& doc, const std::filesystem::path& path);
Document loadFromFile(const std::filesystem::path& path);

// ---- The whole design (version 8 on) ----
// Version 8 files have no features. Version 7 and older files load as one sketch ("Sketch 1") on the XY plane,
// keeping their solids with it.
json::Value designToJson(const Design& design);
Design designFromJson(const json::Value& v);  // throws SketchFormatError
std::string saveDesignToString(const Design& design);
Design loadDesignFromString(const std::string& text);
void saveDesignToFile(const Design& design, const std::filesystem::path& path);
Design loadDesignFromFile(const std::filesystem::path& path);

}  // namespace pensketch
