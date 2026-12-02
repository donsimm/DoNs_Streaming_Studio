#pragma once

#include <QList>
#include <QtGlobal>

// Farbrechnung der Hintergrund-Quelle (P16 B1, Plan Abschnitt 5.2): OKLCH → sRGB mit Beschneiden
// auf den sRGB-Raum, Stopps der drei Farbschichten und der Farbleiste, Übergang des Farbtons. Nur
// Qt Core (CLAUDE.md Regel 9). Beide Zeichner bekommen fertige sRGB-Stopps; die Seite rechnet
// dieselben Formeln in web/hintergrund.js (K-06), so hängt das Bild nicht davon ab, wie ein
// Browser oklch() mischt.
//
// Quellen (ohne Netz gesammelt, build/vorlage-p16/recherche-apis.md, Abschnitt 5):
//   OKLab, Matrizen beider Richtungen: https://bottosson.github.io/posts/oklab/
//   OKLCH, Beschneiden (Binärsuche über die Chroma, deltaEOK, JND 0,02, epsilon 0,0001),
//   Interpolation von Verläufen in OKLab, Farbton auf dem kürzeren Weg («shorter»):
//   https://www.w3.org/TR/css-color-4/ (#binsearch, #hue-interpolation)
//   https://www.w3.org/TR/css-images-4/ (Standard-Interpolation von Verläufen: oklab)

namespace dss {

// sRGB mit Gamma, Kanäle 0 bis 1 (ausserhalb, solange nicht beschnitten)
struct Srgb
{
    double r = 0;
    double g = 0;
    double b = 0;
};

struct Rgb8
{
    int r = 0;
    int g = 0;
    int b = 0;
    bool operator==(const Rgb8 &) const = default;
};

struct OkLab
{
    double l = 0;
    double a = 0;
    double b = 0;
};

// Farbton h in Grad, 0 bis unter 360
struct OkLch
{
    double l = 0;
    double c = 0;
    double h = 0;
};

OkLab srgbToOkLab(const Srgb &color);
Srgb okLabToSrgb(const OkLab &color); // nicht beschnitten
OkLch okLabToOkLch(const OkLab &color);
OkLab okLchToOkLab(const OkLch &color);
bool inSrgbGamut(const Srgb &color);
// CSS Color 4, «binary search gamut mapping» nach sRGB: Chroma senken, bis die Farbe passt
Srgb gamutMapToSrgb(const OkLch &color);
Rgb8 toRgb8(const Srgb &color); // gerundet und auf 0 bis 255 begrenzt

// Grundfarbe unter dem Bild (#0d0b0a, Vorlage stil-auszug.css)
inline constexpr Rgb8 kBackgroundBaseColor{0x0d, 0x0b, 0x0a};

// Farbschichten über dem Bild, von unten nach oben (Plan 5.2, Punkt 2)
enum class BackgroundLayer { Base, Strong, Glow };

struct ColorStop
{
    double position = 0; // 0 bis 1 entlang des Verlaufs
    Srgb color;
};

inline constexpr double kLayerGradientAngle = 60; // Grad wie CSS linear-gradient(60deg, …)
inline constexpr int kLayerStopCount = 17;
inline constexpr double kLayerMiddleStop = 0.55;
inline constexpr int kBarStopCount = 37;
inline constexpr double kBarLightness = 0.75;
inline constexpr double kBarChroma = 0.15;

// Verlauf einer Schicht: Farbton hue − 25, hue, hue + 25 bei 0 %, 55 %, 100 %, in OKLab gemischt
// und in kLayerStopCount sRGB-Stopps aufgelöst. saturationPercent 0 bis 200.
QList<ColorStop> layerStops(BackgroundLayer layer, double hue, int saturationPercent);
// Deckkraft einer Schicht 0 bis 1; glowPercent 0 bis 100
double layerOpacity(BackgroundLayer layer, int saturationPercent, int glowPercent);

// Farbleiste: Farbton 0 → 360 bei L kBarLightness, C kBarChroma, kBarStopCount Stopps
QList<ColorStop> barStops();
// Farbe am Regler (Füllung des Kreises) für einen Farbton
Srgb barColor(double hue);

// Bahn des Reglers (P16 N1): Mitte des Kreises (Radius kKnobRadiusFactor × Leistenhöhe) von start
// (Farbton 0) bis end (360), so dass der Kreis immer ganz im Kasten liegt; der Verlauf der Leiste
// liegt auf derselben Bahn. Ist der Kasten schmaler als der Kreis: start = end = Mitte.
// Senkrecht: Mitte bei Höhe − Radius − kKnobBottomGap (1 px über dem unteren Rand: die geglättete
// Kante des Rings liegt so ganz im Bild und hat eine Zeile darunter, an der der Bildvergleich sie
// als Kante erkennt).
inline constexpr double kKnobRadiusFactor = 1.25;
inline constexpr double kKnobBottomGap = 1;
struct KnobTrack
{
    double start = 0;
    double end = 0;
    double x(double hue) const; // Mitte des Kreises für einen Farbton
};
KnobTrack knobTrack(double width, double barHeight);

// Übergang des Farbtons (Plan 5.2, Punkt 6)
inline constexpr qint64 kHueTransitionMs = 4000;
double normalizeHue(double hue); // 0 bis unter 360
// Weg auf dem kürzeren Bogen, −180 bis 180 (genau 180 Grad: in positiver Richtung)
double hueDelta(double from, double to);
// «ease-in-out» kubisch: 4t³ bis zur Mitte, danach 1 − (−2t + 2)³ / 2; t wird auf 0 bis 1 begrenzt
double easeInOutCubic(double t);
// Farbton elapsedMs nach dem Start eines Übergangs von from nach to, 0 bis unter 360
double transitionHue(double from, double to, qint64 elapsedMs);

} // namespace dss
