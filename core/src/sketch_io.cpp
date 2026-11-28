#include "pensketch/sketch_io.h"

#include <cmath>
#include <fstream>
#include <iterator>
#include <sstream>
#include <system_error>

namespace pensketch {

namespace {

// Points are stored as arrays in this field order (declared in the file).
const char* const kPointFields[] = {"x", "y", "t", "pressure", "tiltX", "tiltY"};
constexpr std::size_t kPointFieldCount = 6;

double roundTo(double v, double step) { return std::round(v / step) * step; }

json::Value pointToJson(const StrokePoint& p) {
    // Round to sensible resolution: 1 micron, 0.01 ms, 1/10000 pressure, 0.01 degree.
    return json::Array{roundTo(p.pos.x, 1e-3), roundTo(p.pos.y, 1e-3), roundTo(p.timeMs, 1e-2),
                       roundTo(p.pressure, 1e-4), roundTo(p.tiltX, 1e-2), roundTo(p.tiltY, 1e-2)};
}

[[noreturn]] void bad(const std::string& msg) { throw SketchFormatError("Not a valid sketch: " + msg); }

const json::Value& require(const json::Value& obj, const char* key) {
    const json::Value* v = obj.find(key);
    if (!v) bad(std::string("missing \"") + key + "\"");
    return *v;
}

double number(const json::Value& v, const char* what) {
    if (!v.isNumber()) bad(std::string(what) + " is not a number");
    return v.asNumber();
}

}  // namespace

json::Value documentToJson(const Document& doc) {
    json::Value root;
    root.set("format", kSketchFormatName);
    root.set("version", kSketchFormatVersion);
    json::Value units;
    units.set("length", "mm");
    units.set("time", "ms");
    units.set("angle", "deg");
    root.set("units", units);
    json::Array fields;
    for (const char* f : kPointFields) fields.emplace_back(f);
    root.set("pointFields", fields);

    json::Array strokes;
    for (const Stroke& s : doc.strokes()) {
        json::Value js;
        js.set("id", static_cast<unsigned long long>(s.id));
        js.set("width", roundTo(s.style.widthMm, 1e-4));
        js.set("color", s.style.color.toHex());
        json::Array pts;
        pts.reserve(s.points.size());
        for (const auto& p : s.points) pts.push_back(pointToJson(p));
        js.set("points", std::move(pts));
        strokes.push_back(std::move(js));
    }
    root.set("strokes", std::move(strokes));
    return root;
}

Document documentFromJson(const json::Value& root) {
    if (!root.isObject()) bad("the top level is not an object");
    const json::Value& fmt = require(root, "format");
    if (!fmt.isString() || fmt.asString() != kSketchFormatName) bad("\"format\" is not \"pensketch\"");
    const double version = number(require(root, "version"), "\"version\"");
    if (version < 1 || version > kSketchFormatVersion)
        bad("version " + std::to_string(static_cast<int>(version)) + " is not supported");

    // Map the file's point field order onto ours, so files may reorder or add fields.
    std::size_t fieldIndex[kPointFieldCount];
    for (std::size_t i = 0; i < kPointFieldCount; ++i) fieldIndex[i] = static_cast<std::size_t>(-1);
    if (const json::Value* pf = root.find("pointFields")) {
        if (!pf->isArray()) bad("\"pointFields\" is not an array");
        const auto& arr = pf->asArray();
        for (std::size_t j = 0; j < arr.size(); ++j) {
            if (!arr[j].isString()) bad("\"pointFields\" holds a non-string");
            for (std::size_t i = 0; i < kPointFieldCount; ++i)
                if (arr[j].asString() == kPointFields[i]) fieldIndex[i] = j;
        }
    } else {
        for (std::size_t i = 0; i < kPointFieldCount; ++i) fieldIndex[i] = i;
    }
    if (fieldIndex[0] == static_cast<std::size_t>(-1) || fieldIndex[1] == static_cast<std::size_t>(-1))
        bad("\"pointFields\" must include x and y");

    const json::Value& strokesV = require(root, "strokes");
    if (!strokesV.isArray()) bad("\"strokes\" is not an array");

    std::vector<Stroke> strokes;
    for (const auto& js : strokesV.asArray()) {
        if (!js.isObject()) bad("a stroke is not an object");
        Stroke s;
        if (const json::Value* id = js.find("id")) {
            const double d = number(*id, "a stroke id");
            if (d < 0 || d != std::floor(d)) bad("a stroke id is not a whole number");
            s.id = static_cast<StrokeId>(d);
        }
        if (const json::Value* w = js.find("width")) s.style.widthMm = number(*w, "a stroke width");
        if (const json::Value* c = js.find("color")) {
            if (!c->isString() || !Color::fromHex(c->asString(), s.style.color))
                bad("a stroke color is not #rrggbb");
        }
        const json::Value& pts = require(js, "points");
        if (!pts.isArray()) bad("stroke points are not an array");
        for (const auto& jp : pts.asArray()) {
            if (!jp.isArray()) bad("a point is not an array");
            const auto& a = jp.asArray();
            auto field = [&](std::size_t i, double def) {
                const std::size_t j = fieldIndex[i];
                if (j == static_cast<std::size_t>(-1) || j >= a.size()) return def;
                return number(a[j], "a point value");
            };
            if (fieldIndex[0] >= a.size() || fieldIndex[1] >= a.size()) bad("a point has no x or y");
            StrokePoint p;
            p.pos = {field(0, 0.0), field(1, 0.0)};
            p.timeMs = field(2, 0.0);
            p.pressure = field(3, 0.5);
            p.tiltX = field(4, 0.0);
            p.tiltY = field(5, 0.0);
            s.points.push_back(p);
        }
        strokes.push_back(std::move(s));
    }

    // Duplicate ids would break undo; renumber any repeats.
    for (std::size_t i = 0; i < strokes.size(); ++i)
        for (std::size_t j = 0; j < i; ++j)
            if (strokes[i].id != 0 && strokes[i].id == strokes[j].id) {
                strokes[i].id = 0;
                break;
            }

    Document doc;
    doc.replaceAll(std::move(strokes));
    return doc;
}

std::string saveToString(const Document& doc) {
    json::WriteOptions opts;
    opts.indent = 1;
    opts.precision = 10;
    return json::write(documentToJson(doc), opts) + "\n";
}

Document loadFromString(const std::string& text) {
    json::Value v;
    try {
        v = json::parse(text);
    } catch (const json::Error& e) {
        throw SketchFormatError(std::string("Not valid JSON: ") + e.what());
    }
    return documentFromJson(v);
}

void saveToFile(const Document& doc, const std::filesystem::path& path) {
    const std::string text = saveToString(doc);
    std::filesystem::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("Cannot write " + tmp.string());
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.close();
        if (!out) throw std::runtime_error("Cannot write " + tmp.string());
    }
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        throw std::runtime_error("Cannot replace " + path.string());
    }
}

Document loadFromFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot open " + path.string());
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return loadFromString(text);
}

}  // namespace pensketch
