#include "backgroundcolors.h"

#include <algorithm>
#include <cmath>

namespace dss {

namespace {

constexpr double kPi = 3.14159265358979323846;

double toLinear(double c)
{
    const double magnitude = std::abs(c);
    const double linear = magnitude <= 0.04045 ? magnitude / 12.92 : std::pow((magnitude + 0.055) / 1.055, 2.4);
    return std::copysign(linear, c);
}

double toGamma(double c)
{
    const double magnitude = std::abs(c);
    const double gamma = magnitude <= 0.0031308 ? 12.92 * magnitude : 1.055 * std::pow(magnitude, 1 / 2.4) - 0.055;
    return std::copysign(gamma, c);
}

Srgb clipToSrgb(const Srgb &color)
{
    return {std::clamp(color.r, 0.0, 1.0), std::clamp(color.g, 0.0, 1.0), std::clamp(color.b, 0.0, 1.0)};
}

double deltaEOk(const OkLab &x, const OkLab &y)
{
    return std::hypot(x.l - y.l, x.a - y.a, x.b - y.b);
}

OkLab mix(const OkLab &x, const OkLab &y, double t)
{
    return {x.l + (y.l - x.l) * t, x.a + (y.a - x.a) * t, x.b + (y.b - x.b) * t};
}

struct LayerValues
{
    double lightness[3];
    double chroma[3];
    double chromaFactor;
};

// Werte der Vorlage stil-auszug.css (.hg-grund, .hg-kraeftig, .hg-glow), Plan 5.2, Punkt 2
LayerValues layerValues(BackgroundLayer layer, double s)
{
    switch (layer) {
    case BackgroundLayer::Base:
        return {{0.74, 0.82, 0.88}, {0.17, 0.16, 0.13}, std::max(1.0, s)};
    case BackgroundLayer::Strong:
        return {{0.62, 0.68, 0.74}, {0.17, 0.16, 0.13}, 1.3};
    case BackgroundLayer::Glow:
        return {{0.55, 0.6, 0.65}, {0.17, 0.16, 0.13}, 1.2};
    }
    return {};
}

} // namespace

OkLab srgbToOkLab(const Srgb &color)
{
    const double r = toLinear(color.r);
    const double g = toLinear(color.g);
    const double b = toLinear(color.b);
    const double l = std::cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const double m = std::cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const double s = std::cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    return {0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
            1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
            0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s};
}

Srgb okLabToSrgb(const OkLab &color)
{
    const double l_ = color.l + 0.3963377774 * color.a + 0.2158037573 * color.b;
    const double m_ = color.l - 0.1055613458 * color.a - 0.0638541728 * color.b;
    const double s_ = color.l - 0.0894841775 * color.a - 1.2914855480 * color.b;
    const double l = l_ * l_ * l_;
    const double m = m_ * m_ * m_;
    const double s = s_ * s_ * s_;
    return {toGamma(+4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s),
            toGamma(-1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s),
            toGamma(-0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s)};
}

OkLch okLabToOkLch(const OkLab &color)
{
    return {color.l, std::hypot(color.a, color.b), normalizeHue(std::atan2(color.b, color.a) * 180 / kPi)};
}

OkLab okLchToOkLab(const OkLch &color)
{
    const double radians = color.h * kPi / 180;
    return {color.l, color.c * std::cos(radians), color.c * std::sin(radians)};
}

bool inSrgbGamut(const Srgb &color)
{
    // Reserve für Rundungsfehler der Matrizen mit 10 Stellen (Hin und zurück bis etwa 2e-6),
    // weit unter einer Stufe von 8 Bit (1/255)
    constexpr double tolerance = 1e-5;
    auto inside = [](double c) { return c >= -tolerance && c <= 1 + tolerance; };
    return inside(color.r) && inside(color.g) && inside(color.b);
}

Srgb gamutMapToSrgb(const OkLch &color)
{
    // CSS Color 4, «Binary Search Gamut Mapping with Local MINDE», Schritte wie dort
    if (color.l >= 1)
        return {1, 1, 1};
    if (color.l <= 0)
        return {0, 0, 0};
    const Srgb origin = okLabToSrgb(okLchToOkLab(color));
    if (inSrgbGamut(origin))
        return clipToSrgb(origin);

    constexpr double jnd = 0.02;
    constexpr double epsilon = 0.0001;
    OkLch current = color;
    Srgb clipped = clipToSrgb(origin);
    double e = deltaEOk(srgbToOkLab(clipped), okLchToOkLab(current));
    if (e < jnd)
        return clipped;

    double min = 0;
    double max = color.c;
    bool minInGamut = true;
    while (max - min > epsilon) {
        const double chroma = (min + max) / 2;
        current.c = chroma;
        const Srgb candidate = okLabToSrgb(okLchToOkLab(current));
        if (minInGamut && inSrgbGamut(candidate)) {
            min = chroma;
            continue;
        }
        clipped = clipToSrgb(candidate);
        e = deltaEOk(srgbToOkLab(clipped), okLchToOkLab(current));
        if (e < jnd) {
            if (jnd - e < epsilon)
                return clipped;
            minInGamut = false;
            min = chroma;
        } else {
            max = chroma;
        }
    }
    return clipped;
}

Rgb8 toRgb8(const Srgb &color)
{
    auto channel = [](double c) { return static_cast<int>(std::lround(std::clamp(c, 0.0, 1.0) * 255)); };
    return {channel(color.r), channel(color.g), channel(color.b)};
}

QList<ColorStop> layerStops(BackgroundLayer layer, double hue, int saturationPercent)
{
    const LayerValues values = layerValues(layer, saturationPercent / 100.0);
    OkLab ends[3];
    for (int i = 0; i < 3; ++i)
        ends[i] = okLchToOkLab({values.lightness[i], values.chroma[i] * values.chromaFactor,
                                normalizeHue(hue + (i - 1) * 25)});

    // Je 9 Stopps von 0 bis 55 % und von 55 bis 100 %, der Stopp bei 55 % gemeinsam: so liegt der
    // Knick des Verlaufs genau auf einem Stopp. Gemischt in OKLab wie CSS (ohne Angabe: oklab),
    // beschnitten erst danach, wie beim Zeichnen im Browser.
    constexpr int perHalf = (kLayerStopCount - 1) / 2;
    QList<ColorStop> stops;
    stops.reserve(kLayerStopCount);
    for (int i = 0; i < kLayerStopCount; ++i) {
        const bool first = i <= perHalf;
        const double t = first ? double(i) / perHalf : double(i - perHalf) / perHalf;
        const double position = first ? t * kLayerMiddleStop : kLayerMiddleStop + t * (1 - kLayerMiddleStop);
        const OkLab lab = first ? mix(ends[0], ends[1], t) : mix(ends[1], ends[2], t);
        stops.append({position, gamutMapToSrgb(okLabToOkLch(lab))});
    }
    return stops;
}

double layerOpacity(BackgroundLayer layer, int saturationPercent, int glowPercent)
{
    const double s = saturationPercent / 100.0;
    const double g = glowPercent / 100.0;
    switch (layer) {
    case BackgroundLayer::Base:
        return std::clamp(s, 0.0, 1.0);
    case BackgroundLayer::Strong:
        return 0.35 * std::clamp(s - 1, 0.0, 1.0); // --bild-kraeftig
    case BackgroundLayer::Glow:
        return 0.36 * std::clamp(g, 0.0, 1.0) * std::clamp(s, 0.0, 1.0); // --bild-schein
    }
    return 0;
}

QList<ColorStop> barStops()
{
    QList<ColorStop> stops;
    stops.reserve(kBarStopCount);
    for (int i = 0; i < kBarStopCount; ++i) {
        const double t = double(i) / (kBarStopCount - 1);
        // Farbton 360 ist wieder Rot; normalizeHue gäbe 0, das ergibt dieselbe Farbe
        stops.append({t, barColor(t * 360)});
    }
    return stops;
}

Srgb barColor(double hue)
{
    return gamutMapToSrgb({kBarLightness, kBarChroma, normalizeHue(hue)});
}

KnobTrack knobTrack(double width, double barHeight)
{
    const double radius = kKnobRadiusFactor * barHeight;
    if (width < 2 * radius)
        return {width / 2, width / 2};
    return {radius, width - radius};
}

double KnobTrack::x(double hue) const
{
    return start + normalizeHue(hue) / 360.0 * (end - start);
}

double normalizeHue(double hue)
{
    double h = std::fmod(hue, 360.0);
    if (h < 0)
        h += 360;
    return h >= 360 ? 0 : h;
}

double hueDelta(double from, double to)
{
    // CSS Color 4, «shorter»: Unterschied über 180 Grad um 360 verkürzen. Abweichung: genau −180
    // wird +180, damit beide Richtungen eines Gegenfarbtons gleich laufen (CSS behält −180).
    double delta = normalizeHue(to) - normalizeHue(from);
    if (delta > 180)
        delta -= 360;
    else if (delta <= -180)
        delta += 360;
    return delta;
}

double easeInOutCubic(double t)
{
    t = std::clamp(t, 0.0, 1.0);
    if (t < 0.5)
        return 4 * t * t * t;
    const double u = -2 * t + 2;
    return 1 - u * u * u / 2;
}

double transitionHue(double from, double to, qint64 elapsedMs)
{
    const double t = double(elapsedMs) / kHueTransitionMs;
    return normalizeHue(from + hueDelta(from, to) * easeInOutCubic(t));
}

} // namespace dss
