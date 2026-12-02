#include "colorarea.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace dss {

namespace {

RoundedBox inset(const RoundedBox &box, double d)
{
    return {box.x + d, box.y + d, std::max(box.width - 2 * d, 0.0), std::max(box.height - 2 * d, 0.0),
            std::max(box.radius - d, 0.0)};
}

} // namespace

ColorAreaGeometry colorAreaGeometry(double width, double height, ColorAreaShape shape, int border, int radius)
{
    width = std::max(width, 0.0);
    height = std::max(height, 0.0);
    const double half = std::min(width, height) / 2;
    ColorAreaGeometry g;
    g.outer = {0, 0, width, height, std::min(double(radius), half)};
    g.border = std::min(double(std::max(border, 0)), half);
    if (shape == ColorAreaShape::Frame) {
        g.opening = inset(g.outer, g.border);
        g.hasOpening = true;
        g.line = inset(g.outer, g.border / 2);
    } else {
        g.line = g.outer;
    }
    return g;
}

double roundedBoxPerimeter(const RoundedBox &box)
{
    if (box.isEmpty())
        return 0;
    const double r = box.radius;
    return 2 * (box.width - 2 * r) + 2 * (box.height - 2 * r) + 2 * std::numbers::pi * r;
}

QPointF roundedBoxPoint(const RoundedBox &box, double s)
{
    const double perimeter = roundedBoxPerimeter(box);
    if (perimeter <= 0)
        return {box.x, box.y};
    s = std::fmod(s, perimeter);
    if (s < 0)
        s += perimeter;
    const double r = box.radius;
    const double sw = box.width - 2 * r;
    const double sh = box.height - 2 * r;
    const double arc = std::numbers::pi * r / 2;
    const double left = box.x;
    const double top = box.y;
    const double right = box.x + box.width;
    const double bottom = box.y + box.height;
    // Gerade: Länge, Anfang, Richtung; Ecke danach: Mitte und Startwinkel (Uhrzeigersinn bei y nach
    // unten = steigender Winkel)
    struct Side
    {
        double length, x0, y0, dx, dy, cx, cy, angle;
    };
    const Side sides[4] = {
        {sw, left + r, top, 1, 0, right - r, top + r, -std::numbers::pi / 2},   // oben, Ecke rechts oben
        {sh, right, top + r, 0, 1, right - r, bottom - r, 0},                   // rechts, Ecke rechts unten
        {sw, right - r, bottom, -1, 0, left + r, bottom - r, std::numbers::pi / 2}, // unten, Ecke links unten
        {sh, left, bottom - r, 0, -1, left + r, top + r, std::numbers::pi},     // links, Ecke links oben
    };
    for (const Side &side : sides) {
        if (s <= side.length)
            return {side.x0 + side.dx * s, side.y0 + side.dy * s};
        s -= side.length;
        if (s <= arc && r > 0) {
            const double a = side.angle + s / r;
            return {side.cx + r * std::cos(a), side.cy + r * std::sin(a)};
        }
        s -= arc;
    }
    // Rundungsrest am Ende der Runde: Anfang
    return {left + r, top};
}

QList<ColorAreaLight> colorAreaLights(const ColorAreaGeometry &geometry, double phase)
{
    QList<ColorAreaLight> lights;
    const double perimeter = roundedBoxPerimeter(geometry.line);
    if (perimeter <= 0)
        return lights;
    const double tail = std::min(perimeter * kColorAreaTailShare, kColorAreaTailMax);
    const int count = std::min(int(std::floor(tail / kColorAreaLightSpacing)) + 1, kColorAreaLightMax);
    const double head = phase * perimeter;
    const double radius = geometry.border / 2 + kColorAreaLightExtra;
    lights.reserve(count);
    for (int i = count - 1; i >= 0; --i) {
        const double back = i * kColorAreaLightSpacing;
        const double u = tail > 0 ? back / tail : 0;
        const QPointF p = roundedBoxPoint(geometry.line, head - back);
        lights.append({p.x(), p.y(), radius, kColorAreaLightOpacity * (1 - u) * (1 - u)});
    }
    return lights;
}

} // namespace dss
