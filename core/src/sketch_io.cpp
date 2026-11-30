#include "pensketch/sketch_io.h"

#include "pensketch/spline.h"

#include <algorithm>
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

const char* refName(PointRef r) {
    switch (r) {
        case PointRef::Start: return "start";
        case PointRef::End: return "end";
        case PointRef::Centre: return "centre";
        case PointRef::Whole: return "whole";
    }
    return "start";
}

PointRef refFromName(const json::Value* v) {
    if (!v) return PointRef::Start;
    if (!v->isString()) bad("a point reference is not a string");
    const std::string& s = v->asString();
    if (s == "start") return PointRef::Start;
    if (s == "end") return PointRef::End;
    if (s == "centre") return PointRef::Centre;
    if (s == "whole") return PointRef::Whole;
    bad("unknown point reference \"" + s + "\"");
}

json::Value vecToJson(Vec2 v) { return json::Array{roundTo(v.x, 1e-4), roundTo(v.y, 1e-4)}; }

Vec2 vecFromJson(const json::Value& v, const char* what) {
    if (!v.isArray() || v.asArray().size() != 2) bad(std::string(what) + " is not [x, y]");
    return {number(v.asArray()[0], what), number(v.asArray()[1], what)};
}

PrimitiveId idFrom(const json::Value& obj, const char* key) {
    const json::Value* v = obj.find(key);
    if (!v) return 0;
    const double d = number(*v, key);
    if (d < 0 || d != std::floor(d)) bad(std::string(key) + " is not a whole number");
    return static_cast<PrimitiveId>(d);
}

json::Value v3ToJson(Vec3 v, double step = 1e-4) {
    return json::Array{roundTo(v.x, step), roundTo(v.y, step), roundTo(v.z, step)};
}

Vec3 v3FromJson(const json::Value& v, const char* what) {
    if (!v.isArray() || v.asArray().size() != 3) bad(std::string(what) + " is not [x, y, z]");
    const auto& a = v.asArray();
    return Vec3{number(a[0], what), number(a[1], what), number(a[2], what)};
}

json::Value solidsToJson(const std::vector<Solid>& list) {
    json::Array solids;
    for (const Solid& s : list) {
        json::Value js;
        js.set("id", static_cast<unsigned long long>(s.id));
        if (s.kind == SolidKind::Cylinder) {
            js.set("type", "cylinder");
            js.set("base", v3ToJson(s.base));
            js.set("axis", v3ToJson(s.axis, 1e-9));
            js.set("radius", roundTo(s.radius, 1e-4));
            js.set("height", roundTo(s.height, 1e-4));
        } else {
            js.set("type", "polyhedron");
            json::Array vs;
            for (const Vec3& v : s.vertices) vs.push_back(v3ToJson(v));
            js.set("vertices", std::move(vs));
            json::Array fs;
            for (const auto& f : s.faces) {
                json::Array jf;
                for (int i : f) jf.push_back(static_cast<double>(i));
                fs.push_back(std::move(jf));
            }
            js.set("faces", std::move(fs));
        }
        solids.push_back(std::move(js));
    }
    return solids;
}

std::vector<Solid> solidsFromJson(const json::Value& sv) {
    if (!sv.isArray()) bad("\"solids\" is not an array");
    std::vector<Solid> solids;
    for (const auto& js : sv.asArray()) {
        if (!js.isObject()) bad("a solid is not an object");
        Solid s;
        s.id = idFrom(js, "id");
        const json::Value& type = require(js, "type");
        if (!type.isString()) bad("a solid type is not a string");
        if (type.asString() == "cylinder") {
            s.kind = SolidKind::Cylinder;
            s.base = v3FromJson(require(js, "base"), "a cylinder base");
            s.axis = normalized(v3FromJson(require(js, "axis"), "a cylinder axis"));
            s.radius = number(require(js, "radius"), "a cylinder radius");
            s.height = number(require(js, "height"), "a cylinder height");
            if (!(s.radius > 0) || !(s.height > 0) || length(s.axis) < 0.5) bad("a cylinder has no size");
        } else if (type.asString() == "polyhedron") {
            s.kind = SolidKind::Polyhedron;
            const json::Value& vs = require(js, "vertices");
            if (!vs.isArray()) bad("solid vertices are not an array");
            for (const auto& v : vs.asArray()) s.vertices.push_back(v3FromJson(v, "a solid vertex"));
            const json::Value& fs = require(js, "faces");
            if (!fs.isArray()) bad("solid faces are not an array");
            for (const auto& f : fs.asArray()) {
                if (!f.isArray()) bad("a solid face is not an array");
                std::vector<int> face;
                for (const auto& i : f.asArray()) {
                    const double d = number(i, "a face vertex index");
                    if (d < 0 || d >= static_cast<double>(s.vertices.size()) || d != std::floor(d))
                        bad("a face refers to a vertex that isn't there");
                    face.push_back(static_cast<int>(d));
                }
                if (face.size() < 3) bad("a solid face has fewer than 3 corners");
                s.faces.push_back(std::move(face));
            }
        } else {
            continue;  // a kind of solid this version doesn't know: skipped
        }
        solids.push_back(std::move(s));
    }
    return solids;
}

json::Value documentToJson(const Document& doc) {
    json::Value root;
    root.set("format", kSketchFormatName);
    root.set("version", kSingleSketchFormatVersion);
    json::Value units;
    units.set("length", "mm");
    units.set("time", "ms");
    units.set("angle", "deg");
    root.set("units", units);
    json::Array fields;
    for (const char* f : kPointFields) fields.emplace_back(f);
    root.set("pointFields", fields);

    auto strokeJson = [](const Stroke& s) {
        json::Value js;
        js.set("id", static_cast<unsigned long long>(s.id));
        js.set("width", roundTo(s.style.widthMm, 1e-4));
        js.set("color", s.style.color.toHex());
        if (s.construction) js.set("construction", true);  // version 6
        if (s.solid) js.set("solid", static_cast<unsigned long long>(s.solid));  // version 7
        json::Array pts;
        pts.reserve(s.points.size());
        for (const auto& p : s.points) pts.push_back(pointToJson(p));
        js.set("points", std::move(pts));
        return js;
    };
    json::Array strokes;
    for (const Stroke& s : doc.strokes()) strokes.push_back(strokeJson(s));
    root.set("strokes", std::move(strokes));

    json::Array geom;
    for (const Primitive& p : doc.geometry()) {
        json::Value g;
        g.set("id", static_cast<unsigned long long>(p.id));
        switch (p.kind) {
            case PrimitiveKind::Line:
                g.set("type", "line");
                g.set("start", vecToJson(p.a));
                g.set("end", vecToJson(p.b));
                break;
            case PrimitiveKind::Arc:
                g.set("type", "arc");
                g.set("start", vecToJson(p.a));
                g.set("end", vecToJson(p.b));
                g.set("centre", vecToJson(p.centre));
                g.set("radius", roundTo(p.radius, 1e-4));
                g.set("ccw", p.ccw);
                break;
            case PrimitiveKind::Circle:
                g.set("type", "circle");
                g.set("centre", vecToJson(p.centre));
                g.set("radius", roundTo(p.radius, 1e-4));
                break;
            case PrimitiveKind::Spline: {
                // Version 3: a cubic B-spline. Knots are uniform (clamped when
                // open, periodic when closed); written out for other programs.
                g.set("type", "spline");
                g.set("degree", kSplineDegree);
                g.set("closed", p.closed);
                json::Array cps;
                for (Vec2 c : p.ctrl) cps.push_back(vecToJson(c));
                g.set("control", std::move(cps));
                json::Array knots;
                for (double k : splineKnots(p.ctrl.size(), p.closed)) knots.push_back(roundTo(k, 1e-9));
                g.set("knots", std::move(knots));
                break;
            }
        }
        if (p.source) g.set("stroke", static_cast<unsigned long long>(p.source));
        if (!p.alsoFrom.empty()) {
            json::Array also;
            for (StrokeId s : p.alsoFrom) also.push_back(static_cast<unsigned long long>(s));
            g.set("alsoStrokes", std::move(also));
        }
        if (p.construction) g.set("construction", true);
        geom.push_back(std::move(g));
    }
    root.set("geometry", std::move(geom));

    json::Array cons;
    for (const Constraint& c : doc.constraints()) {
        json::Value jc;
        jc.set("id", static_cast<unsigned long long>(c.id));
        jc.set("type", constraintName(c.type));
        jc.set("p1", static_cast<unsigned long long>(c.p1));
        const bool usesRefs = c.type == ConstraintType::Coincident || c.type == ConstraintType::Tangent ||
                              c.type == ConstraintType::PairDistance || c.type == ConstraintType::Symmetric;
        if (usesRefs) jc.set("ref1", refName(c.r1));
        if (c.p2) {
            jc.set("p2", static_cast<unsigned long long>(c.p2));
            if (usesRefs) jc.set("ref2", refName(c.r2));
        }
        if (c.p3) jc.set("p3", static_cast<unsigned long long>(c.p3));  // version 6: symmetric about this line
        if (c.type == ConstraintType::Tangent && c.axis == 1) jc.set("inside", true);  // version 6
        if (c.type == ConstraintType::Distance || c.type == ConstraintType::Radius ||
            c.type == ConstraintType::PairDistance || c.type == ConstraintType::Angle) {  // version 5
            jc.set("value", roundTo(c.value, 1e-6));
            if (c.driven) jc.set("driven", true);
            jc.set("offset", vecToJson(c.dimOffset));
            if (c.axis == 1) jc.set("axis", "horizontal");
            if (c.axis == 2) jc.set("axis", "vertical");
            if (c.supplement) jc.set("supplement", true);
        }
        cons.push_back(std::move(jc));
    }
    root.set("constraints", std::move(cons));

    // Version 4: text.
    json::Array texts;
    for (const TextItem& t : doc.texts()) {
        json::Value jt;
        jt.set("id", static_cast<unsigned long long>(t.id));
        jt.set("text", t.text);
        jt.set("at", vecToJson(t.anchor));
        jt.set("height", roundTo(t.heightMm, 1e-4));
        if (!t.font.empty()) jt.set("font", t.font);
        if (t.bold) jt.set("bold", true);
        if (t.italic) jt.set("italic", true);
        if (t.attachedTo) {
            json::Value ja;
            ja.set("p", static_cast<unsigned long long>(t.attachedTo->id));
            ja.set("ref", refName(t.attachedTo->ref));
            ja.set("offset", vecToJson(t.attachedTo->offset));
            jt.set("attachedTo", std::move(ja));
        }
        if (!t.ink.empty()) {
            json::Array ink;
            for (const Stroke& s : t.ink) ink.push_back(strokeJson(s));
            jt.set("ink", std::move(ink));
        }
        texts.push_back(std::move(jt));
    }
    root.set("texts", std::move(texts));

    // Version 7: 3D solids (only written when there are some).
    if (!doc.solids().empty()) root.set("solids", solidsToJson(doc.solids()));
    return root;
}

Document documentFromJson(const json::Value& root) {
    if (!root.isObject()) bad("the top level is not an object");
    const json::Value& fmt = require(root, "format");
    if (!fmt.isString() || fmt.asString() != kSketchFormatName) bad("\"format\" is not \"pensketch\"");
    const double version = number(require(root, "version"), "\"version\"");
    if (version < 1 || version > kSingleSketchFormatVersion)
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

    auto parseStroke = [&](const json::Value& js) {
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
        if (const json::Value* cv = js.find("construction")) s.construction = cv->isBool() && cv->asBool();
        if (js.find("solid")) s.solid = idFrom(js, "solid");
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
        return s;
    };
    std::vector<Stroke> strokes;
    for (const auto& js : strokesV.asArray()) strokes.push_back(parseStroke(js));

    // Duplicate ids would break undo; renumber any repeats.
    for (std::size_t i = 0; i < strokes.size(); ++i)
        for (std::size_t j = 0; j < i; ++j)
            if (strokes[i].id != 0 && strokes[i].id == strokes[j].id) {
                strokes[i].id = 0;
                break;
            }

    Document doc;
    doc.replaceAll(std::move(strokes));

    // Version 2: fitted geometry and constraints (both optional).
    std::vector<Primitive> geom;
    if (const json::Value* gv = root.find("geometry")) {
        if (!gv->isArray()) bad("\"geometry\" is not an array");
        for (const auto& g : gv->asArray()) {
            if (!g.isObject()) bad("a geometry item is not an object");
            const json::Value& type = require(g, "type");
            if (!type.isString()) bad("a geometry type is not a string");
            Primitive p;
            const std::string& ts = type.asString();
            if (ts == "line") {
                p = Primitive::line(vecFromJson(require(g, "start"), "start"), vecFromJson(require(g, "end"), "end"));
            } else if (ts == "arc") {
                p.kind = PrimitiveKind::Arc;
                p.a = vecFromJson(require(g, "start"), "start");
                p.b = vecFromJson(require(g, "end"), "end");
                p.centre = vecFromJson(require(g, "centre"), "centre");
                p.radius = number(require(g, "radius"), "radius");
                if (const json::Value* ccw = g.find("ccw")) {
                    if (!ccw->isBool()) bad("\"ccw\" is not true or false");
                    p.ccw = ccw->asBool();
                }
            } else if (ts == "circle") {
                p = Primitive::circle(vecFromJson(require(g, "centre"), "centre"), number(require(g, "radius"), "radius"));
            } else if (ts == "spline") {
                const json::Value& cv = require(g, "control");
                if (!cv.isArray()) bad("spline \"control\" is not an array");
                std::vector<Vec2> ctrl;
                for (const auto& c : cv.asArray()) ctrl.push_back(vecFromJson(c, "control point"));
                if (ctrl.size() < 4) bad("a spline needs at least 4 control points");
                if (const json::Value* d = g.find("degree"); d && (!d->isNumber() || d->asNumber() != kSplineDegree))
                    bad("only cubic splines (degree 3) are supported");
                bool closed = false;
                if (const json::Value* cl = g.find("closed")) closed = cl->isBool() && cl->asBool();
                p = Primitive::spline(std::move(ctrl), closed);
            } else {
                bad("unknown geometry type \"" + ts + "\"");
            }
            p.id = idFrom(g, "id");
            p.source = idFrom(g, "stroke");
            if (const json::Value* av = g.find("alsoStrokes"); av && av->isArray())
                for (const auto& v : av->asArray())
                    if (v.isNumber() && v.asNumber() > 0) p.alsoFrom.push_back(static_cast<StrokeId>(v.asNumber()));
            if (const json::Value* cv = g.find("construction")) p.construction = cv->isBool() && cv->asBool();
            if (p.radius < 0) bad("a negative radius");
            geom.push_back(p);
        }
    }
    std::vector<Constraint> cons;
    if (const json::Value* cv = root.find("constraints")) {
        if (!cv->isArray()) bad("\"constraints\" is not an array");
        for (const auto& jc : cv->asArray()) {
            if (!jc.isObject()) bad("a constraint is not an object");
            const json::Value& type = require(jc, "type");
            Constraint c;
            if (!type.isString() || !constraintFromName(type.asString(), c.type)) bad("unknown constraint type");
            c.id = idFrom(jc, "id");
            c.p1 = idFrom(jc, "p1");
            c.p2 = idFrom(jc, "p2");
            c.p3 = idFrom(jc, "p3");
            if (const json::Value* in = jc.find("inside"); in && c.type == ConstraintType::Tangent)
                c.axis = in->isBool() && in->asBool() ? 1 : 0;
            c.r1 = refFromName(jc.find("ref1"));
            c.r2 = refFromName(jc.find("ref2"));
            if (c.type == ConstraintType::Distance || c.type == ConstraintType::Radius ||
                c.type == ConstraintType::PairDistance || c.type == ConstraintType::Angle) {
                c.value = number(require(jc, "value"), "a dimension value");
                if (const json::Value* ax = jc.find("axis"); ax && ax->isString())
                    c.axis = ax->asString() == "horizontal" ? 1 : ax->asString() == "vertical" ? 2 : 0;
                if (const json::Value* sp = jc.find("supplement")) c.supplement = sp->isBool() && sp->asBool();
                if (!(c.value > 0)) bad("a dimension value is not positive");
                if (const json::Value* d = jc.find("driven")) c.driven = d->isBool() && d->asBool();
                if (const json::Value* o = jc.find("offset")) c.dimOffset = vecFromJson(*o, "offset");
            }
            cons.push_back(c);
        }
    }
    // Drop constraints that point at geometry that isn't there.
    auto exists = [&](PrimitiveId id) {
        for (const auto& p : geom)
            if (p.id == id && id != 0) return true;
        return false;
    };
    cons.erase(std::remove_if(cons.begin(), cons.end(),
                              [&](const Constraint& c) {
                                  return !exists(c.p1) || (c.p2 && !exists(c.p2)) || (c.p3 && !exists(c.p3)) ||
                                         (c.type == ConstraintType::Symmetric && !c.p3);
                              }),
               cons.end());
    doc.setGeometry(std::move(geom), std::move(cons));

    // Version 4: text (optional).
    std::vector<TextItem> texts;
    if (const json::Value* tv = root.find("texts")) {
        if (!tv->isArray()) bad("\"texts\" is not an array");
        for (const auto& jt : tv->asArray()) {
            if (!jt.isObject()) bad("a text item is not an object");
            TextItem t;
            t.id = idFrom(jt, "id");
            const json::Value& tx = require(jt, "text");
            if (!tx.isString()) bad("a text is not a string");
            t.text = tx.asString();
            t.anchor = vecFromJson(require(jt, "at"), "at");
            if (const json::Value* h = jt.find("height")) t.heightMm = number(*h, "a text height");
            if (!(t.heightMm > 0)) bad("a text height is not positive");
            if (const json::Value* f = jt.find("font"); f && f->isString()) t.font = f->asString();
            if (const json::Value* v = jt.find("bold"); v && v->isBool()) t.bold = v->asBool();
            if (const json::Value* v = jt.find("italic"); v && v->isBool()) t.italic = v->asBool();
            if (const json::Value* ja = jt.find("attachedTo"); ja && ja->isObject()) {
                TextAttachment at;
                at.id = idFrom(*ja, "p");
                at.ref = refFromName(ja->find("ref"));
                if (const json::Value* off = ja->find("offset")) at.offset = vecFromJson(*off, "offset");
                if (at.id && doc.findPrimitive(at.id)) t.attachedTo = at;
            }
            if (const json::Value* ink = jt.find("ink"); ink && ink->isArray())
                for (const auto& js : ink->asArray()) t.ink.push_back(parseStroke(js));
            texts.push_back(std::move(t));
        }
    }
    doc.setTexts(std::move(texts));

    // Version 7: 3D solids (optional).
    if (const json::Value* sv = root.find("solids")) doc.setSolids(solidsFromJson(*sv));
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

// ---- The whole design (version 8) ----

namespace {

json::Value faceTagToJson(const FaceTag& t) {
    json::Value j;
    j.set("feature", static_cast<unsigned long long>(t.feature));
    j.set("role", faceRoleName(t.role));
    if (t.role == FaceRole::Side) j.set("primitive", static_cast<unsigned long long>(t.primitive));
    if (t.index) j.set("index", t.index);
    return j;
}

FaceTag faceTagFromJson(const json::Value& j) {
    if (!j.isObject()) bad("a face reference is not an object");
    FaceTag t;
    t.feature = idFrom(j, "feature");
    const json::Value& role = require(j, "role");
    if (!role.isString()) bad("a face role is not a string");
    if (role.asString() == "startCap") t.role = FaceRole::StartCap;
    else if (role.asString() == "endCap") t.role = FaceRole::EndCap;
    else if (role.asString() == "side") t.role = FaceRole::Side;
    else bad("unknown face role \"" + role.asString() + "\"");
    t.primitive = idFrom(j, "primitive");
    if (const json::Value* i = j.find("index")) t.index = static_cast<int>(number(*i, "a face index"));
    return t;
}

json::Value planeToJson(const Plane& p) {
    json::Value jp;
    jp.set("id", static_cast<unsigned long long>(p.id));
    jp.set("name", p.name);
    jp.set("origin", v3ToJson(p.origin));
    jp.set("normal", v3ToJson(p.normal, 1e-9));
    jp.set("xAxis", v3ToJson(p.xAxis, 1e-9));
    if (p.attached) jp.set("face", faceTagToJson(p.face));  // version 9
    return jp;
}

json::Value featureToJson(const Feature& f) {
    json::Value j;
    j.set("id", static_cast<unsigned long long>(f.id));
    j.set("type", featureKindName(f.kind));
    j.set("name", f.name);
    j.set("sketch", static_cast<unsigned long long>(f.sketch));
    json::Array regions;
    for (Vec2 p : f.regions) regions.push_back(vecToJson(p));
    j.set("regions", std::move(regions));
    j.set("depthType", depthTypeName(f.depthType));
    j.set("depth", roundTo(f.depth, 1e-6));
    if (f.flipped) j.set("flipped", true);
    return j;
}

Feature featureFromJson(const json::Value& j) {
    if (!j.isObject()) bad("a feature is not an object");
    Feature f;
    f.id = idFrom(j, "id");
    const json::Value& type = require(j, "type");
    if (!type.isString()) bad("a feature type is not a string");
    if (type.asString() == "extrude") f.kind = FeatureKind::Extrude;
    else if (type.asString() == "cut") f.kind = FeatureKind::Cut;
    else bad("unknown feature type \"" + type.asString() + "\"");
    if (const json::Value* n = j.find("name"); n && n->isString()) f.name = n->asString();
    f.sketch = idFrom(j, "sketch");
    if (const json::Value* r = j.find("regions")) {
        if (!r->isArray()) bad("feature regions are not an array");
        for (const auto& p : r->asArray()) f.regions.push_back(vecFromJson(p, "a feature region point"));
    }
    if (const json::Value* dt = j.find("depthType")) {
        if (!dt->isString()) bad("a depth type is not a string");
        if (dt->asString() == "blind") f.depthType = DepthType::Blind;
        else if (dt->asString() == "symmetric") f.depthType = DepthType::Symmetric;
        else if (dt->asString() == "throughAll") f.depthType = DepthType::ThroughAll;
        else bad("unknown depth type \"" + dt->asString() + "\"");
    }
    f.depth = number(require(j, "depth"), "a feature depth");
    if (const json::Value* fl = j.find("flipped")) f.flipped = fl->isBool() && fl->asBool();
    return f;
}

Plane planeFromJson(const json::Value& jp) {
    if (!jp.isObject()) bad("a plane is not an object");
    const PlaneId id = idFrom(jp, "id");
    std::string name;
    if (const json::Value* n = jp.find("name"); n && n->isString()) name = n->asString();
    const Vec3 normal = v3FromJson(require(jp, "normal"), "a plane normal");
    if (length(normal) < 0.5) bad("a plane normal has no length");
    Plane p = Plane::make(id, name, v3FromJson(require(jp, "origin"), "a plane origin"), normal,
                          v3FromJson(require(jp, "xAxis"), "a plane x axis"));
    if (const json::Value* f = jp.find("face")) {
        p.attached = true;
        p.face = faceTagFromJson(*f);
    }
    return p;
}

json::Value cameraToJson(const Camera3D& c) {
    json::Value jc;
    jc.set("target", v3ToJson(c.target));
    jc.set("yaw", roundTo(c.yaw * 180.0 / kPi, 1e-6));
    jc.set("pitch", roundTo(c.pitch * 180.0 / kPi, 1e-6));
    jc.set("scale", roundTo(c.scale, 1e-6));
    jc.set("distance", roundTo(c.distance, 1e-4));
    jc.set("perspective", c.perspective);
    return jc;
}

void cameraFromJson(const json::Value& jc, Camera3D& c) {
    if (!jc.isObject()) bad("\"camera\" is not an object");
    if (const json::Value* v = jc.find("target")) c.target = v3FromJson(*v, "the camera target");
    if (const json::Value* v = jc.find("yaw")) c.yaw = number(*v, "the camera yaw") * kPi / 180.0;
    if (const json::Value* v = jc.find("pitch")) c.pitch = number(*v, "the camera pitch") * kPi / 180.0;
    if (const json::Value* v = jc.find("scale")) c.scale = number(*v, "the camera scale");
    if (const json::Value* v = jc.find("distance")) c.distance = number(*v, "the camera distance");
    if (const json::Value* v = jc.find("perspective")) c.perspective = v->isBool() && v->asBool();
    if (!(c.scale > 0)) bad("the camera scale is not positive");
    if (!(c.distance > 0)) c.syncScaleAndDistance(true);
}

void writeFileAtomically(const std::string& text, const std::filesystem::path& path) {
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

}  // namespace

json::Value designToJson(const Design& design) {
    json::Value root;
    root.set("format", kSketchFormatName);
    root.set("version", kSketchFormatVersion);
    json::Value units;
    units.set("length", "mm");
    units.set("time", "ms");
    units.set("angle", "deg");
    root.set("units", units);
    json::Array planes;
    for (const Plane& p : design.planes()) planes.push_back(planeToJson(p));
    root.set("planes", std::move(planes));
    json::Array sketches;
    for (const Sketch& s : design.sketches()) {
        json::Value js;
        js.set("id", static_cast<unsigned long long>(s.id));
        js.set("name", s.name);
        js.set("plane", static_cast<unsigned long long>(s.plane));
        if (s.freeInk) js.set("freeInk", true);
        js.set("content", documentToJson(s.content));
        sketches.push_back(std::move(js));
    }
    root.set("sketches", std::move(sketches));
    root.set("solids", solidsToJson(design.designContent().solids()));
    json::Array features;
    for (const Feature& f : design.features()) features.push_back(featureToJson(f));
    root.set("features", std::move(features));
    // Version 10: 3D ink kept with the features it made (only while they exist).
    json::Array inks;
    for (const Ink3D& k : design.ink3d) {
        if (!design.findFeature(k.feature)) continue;
        json::Value jk;
        jk.set("feature", static_cast<unsigned long long>(k.feature));
        jk.set("sketch", static_cast<unsigned long long>(k.sketch));
        json::Array ids, strokes;
        for (StrokeId id : k.strokeIds) ids.push_back(static_cast<unsigned long long>(id));
        for (const auto& pl : k.strokes) {
            json::Array pts;
            for (const Vec3& p : pl) pts.push_back(v3ToJson(p, 1e-3));
            strokes.push_back(std::move(pts));
        }
        jk.set("strokeIds", std::move(ids));
        jk.set("strokes", std::move(strokes));
        inks.push_back(std::move(jk));
    }
    if (!inks.empty()) root.set("ink3d", std::move(inks));
    root.set("camera", cameraToJson(design.camera));
    if (design.activeSketch) root.set("activeSketch", static_cast<unsigned long long>(design.activeSketch));
    return root;
}

Design designFromJson(const json::Value& root) {
    if (!root.isObject()) bad("the top level is not an object");
    const json::Value& fmt = require(root, "format");
    if (!fmt.isString() || fmt.asString() != kSketchFormatName) bad("\"format\" is not \"pensketch\"");
    const double version = number(require(root, "version"), "\"version\"");
    if (version < 1 || version > kSketchFormatVersion)
        bad("version " + std::to_string(static_cast<int>(version)) + " is not supported");

    Design design;
    if (version < 8) {
        // One sketch, as it was drawn on the page: on the XY plane (seen from
        // the top: the page's x to the right, its y down the screen), with
        // its solids.
        Sketch s;
        s.name = "Sketch 1";
        s.plane = kPlaneXY;
        s.content = documentFromJson(root);
        design.addSketch(std::move(s));
        return design;
    }

    if (const json::Value* pv = root.find("planes")) {
        if (!pv->isArray()) bad("\"planes\" is not an array");
        for (const auto& jp : pv->asArray()) {
            Plane p = planeFromJson(jp);
            if (p.isOrigin()) continue;  // the origin planes are fixed
            if (p.id == 0 || design.findPlane(p.id)) bad("a plane id is missing or repeated");
            design.addPlane(std::move(p));
        }
    }
    const json::Value& sv = require(root, "sketches");
    if (!sv.isArray()) bad("\"sketches\" is not an array");
    for (const auto& js : sv.asArray()) {
        if (!js.isObject()) bad("a sketch is not an object");
        Sketch s;
        s.id = idFrom(js, "id");
        if (const json::Value* n = js.find("name"); n && n->isString()) s.name = n->asString();
        s.plane = js.find("plane") ? idFrom(js, "plane") : kPlaneXY;
        if (!design.findPlane(s.plane)) bad("a sketch is on a plane that isn't there");
        if (const json::Value* f = js.find("freeInk")) s.freeInk = f->isBool() && f->asBool();
        s.content = documentFromJson(require(js, "content"));
        design.addSketch(std::move(s));
    }
    if (const json::Value* solids = root.find("solids")) design.designContent().setSolids(solidsFromJson(*solids));
    if (const json::Value* fv = root.find("features")) {  // version 9 (always empty in version 8)
        if (!fv->isArray()) bad("\"features\" is not an array");
        std::vector<Feature> features;
        for (const auto& jf : fv->asArray()) {
            Feature f = featureFromJson(jf);
            if (f.id == 0) f.id = features.empty() ? 1 : features.back().id + 1;
            for (const auto& g : features)
                if (g.id == f.id) bad("a feature id is repeated");
            if (!design.findSketch(f.sketch)) bad("a feature uses a sketch that isn't there");
            features.push_back(std::move(f));
        }
        design.setFeatures(std::move(features));
    }
    if (const json::Value* iv = root.find("ink3d")) {  // version 10
        if (!iv->isArray()) bad("\"ink3d\" is not an array");
        for (const auto& jk : iv->asArray()) {
            if (!jk.isObject()) bad("a 3D ink entry is not an object");
            Ink3D k;
            k.feature = idFrom(jk, "feature");
            k.sketch = idFrom(jk, "sketch");
            if (const json::Value* ids = jk.find("strokeIds"); ids && ids->isArray())
                for (const auto& v : ids->asArray()) k.strokeIds.push_back(static_cast<StrokeId>(number(v, "a stroke id")));
            const json::Value& sv2 = require(jk, "strokes");
            if (!sv2.isArray()) bad("3D ink strokes are not an array");
            for (const auto& pl : sv2.asArray()) {
                if (!pl.isArray()) bad("a 3D ink stroke is not an array");
                std::vector<Vec3> pts;
                for (const auto& p : pl.asArray()) pts.push_back(v3FromJson(p, "a 3D ink point"));
                k.strokes.push_back(std::move(pts));
            }
            design.ink3d.push_back(std::move(k));
        }
    }
    if (const json::Value* cv = root.find("camera")) {
        cameraFromJson(*cv, design.camera);
        design.cameraSaved = true;
    }
    if (root.find("activeSketch")) {
        const SketchId a = idFrom(root, "activeSketch");
        if (design.findSketch(a)) design.activeSketch = a;
    }
    return design;
}

std::string saveDesignToString(const Design& design) {
    json::WriteOptions opts;
    opts.indent = 1;
    opts.precision = 10;
    return json::write(designToJson(design), opts) + "\n";
}

Design loadDesignFromString(const std::string& text) {
    json::Value v;
    try {
        v = json::parse(text);
    } catch (const json::Error& e) {
        throw SketchFormatError(std::string("Not valid JSON: ") + e.what());
    }
    return designFromJson(v);
}

void saveDesignToFile(const Design& design, const std::filesystem::path& path) {
    writeFileAtomically(saveDesignToString(design), path);
}

Design loadDesignFromFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot open " + path.string());
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return loadDesignFromString(text);
}

}  // namespace pensketch
