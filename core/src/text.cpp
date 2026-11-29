#include "pensketch/text.h"

#include <algorithm>
#include <cmath>

namespace pensketch {

double textHeightFromPoints(double points) { return points * 25.4 / 72.0 / kTextEmPerHeight; }
double pointsFromTextHeight(double heightMm) { return heightMm * kTextEmPerHeight * 72.0 / 25.4; }

bool applyStyle(TextItem& t, const TextStyleChange& c) {
    const TextItem before = t;
    if (c.font && !c.font->empty()) t.font = *c.font;
    if (c.heightMm && *c.heightMm > 0) t.heightMm = *c.heightMm;
    if (c.scale && *c.scale > 0) t.heightMm *= *c.scale;
    t.heightMm = std::clamp(t.heightMm, 0.5, 500.0);
    if (c.bold) t.bold = *c.bold;
    if (c.italic) t.italic = *c.italic;
    return !(t == before);
}

bool TextItem::operator==(const TextItem& o) const {
    const bool attachSame = attachedTo.has_value() == o.attachedTo.has_value() &&
                            (!attachedTo || (attachedTo->id == o.attachedTo->id && attachedTo->ref == o.attachedTo->ref &&
                                             attachedTo->offset == o.attachedTo->offset));
    if (!(id == o.id && text == o.text && anchor == o.anchor && heightMm == o.heightMm && font == o.font && bold == o.bold &&
          italic == o.italic && attachSame &&
          ink.size() == o.ink.size()))
        return false;
    for (std::size_t i = 0; i < ink.size(); ++i)
        if (ink[i].points.size() != o.ink[i].points.size()) return false;
    return true;
}

double estimateTextWidthMm(const std::string& text, double heightMm) {
    // Count characters, not UTF-8 bytes; average glyph about 0.55 of the height.
    std::size_t chars = 0;
    for (unsigned char c : text)
        if ((c & 0xC0) != 0x80) ++chars;
    return std::max<double>(1.0, static_cast<double>(chars)) * 0.55 * heightMm;
}

Rect textBounds(const TextItem& t) {
    Rect r;
    r.add(t.anchor);
    r.add(t.anchor + Vec2{estimateTextWidthMm(t.text, t.heightMm), t.heightMm});
    return r;
}

std::optional<TextId> hitText(const std::vector<TextItem>& texts, Vec2 p, double slop) {
    std::optional<TextId> best;
    double bestD = 1e300;
    for (const auto& t : texts) {
        const Rect b = textBounds(t).inflated(slop);
        if (!b.contains(p)) continue;
        const Vec2 c{0.5 * (b.minX + b.maxX), 0.5 * (b.minY + b.maxY)};
        const double d = distance(c, p);
        if (d < bestD) {
            bestD = d;
            best = t.id;
        }
    }
    return best;
}

Vec2 textAnchorIn(const TextItem& t, const std::vector<Primitive>& geometry) {
    if (t.attachedTo)
        for (const auto& g : geometry)
            if (g.id == t.attachedTo->id) return pointOf(g, t.attachedTo->ref) + t.attachedTo->offset;
    return t.anchor;
}

void followAttachments(std::vector<TextItem>& texts, const std::vector<Primitive>& geometry) {
    for (auto& t : texts) {
        if (!t.attachedTo) continue;
        const Primitive* p = nullptr;
        for (const auto& g : geometry)
            if (g.id == t.attachedTo->id) p = &g;
        if (!p) {
            t.attachedTo.reset();  // the piece is gone: the label stays where it was
            continue;
        }
        t.anchor = pointOf(*p, t.attachedTo->ref) + t.attachedTo->offset;
    }
}

Rect inkBounds(const std::vector<Stroke>& strokes) {
    Rect r;
    for (const auto& s : strokes)
        for (const auto& p : s.points) r.add(p.pos);
    return r;
}

}  // namespace pensketch
