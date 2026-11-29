// Saving and loading sketches as JSON. This file is also the hand-off from
// the Lenovo (sketching) to the desktop (Alibre), so the format is
// documented in docs/sketch-format.md and versioned.
#pragma once

#include <filesystem>
#include <stdexcept>
#include <string>

#include "pensketch/document.h"
#include "pensketch/json.h"

namespace pensketch {

constexpr const char* kSketchFormatName = "pensketch";
constexpr int kSketchFormatVersion = 7;  // 7 solids (3D); 6 symmetric, touching tangents, construction; 5 dimensions; 4 text; 3 splines; 2 geometry and constraints; older still load

class SketchFormatError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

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

}  // namespace pensketch
