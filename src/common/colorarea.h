#pragma once

#include "overlay.h"

#include <QList>
#include <QPointF>

// Geometrie der Farbfläche (P17 F1, Plan Abschnitte 5.1 und 5.3): Umriss, Öffnung, Randlinie, Umfang,
// Punkt bei Bogenlänge und Lichtpunkte des Lichtlaufs. Nur Qt Core (CLAUDE.md Regel 9); die Zeichner
// machen daraus Pfade. Die Seite rechnet dasselbe in web/farbflaeche.js (K-06); tst_farbflaeche
// vergleicht beide.
//
// Alle Lagen in Pixeln im Kasten der Quelle (0, 0 = linke obere Ecke des Kastens, y nach unten).

namespace dss {

inline constexpr int kColorAreaGlowMargin = 24;        // Glow reicht so weit über den Kasten hinaus
inline constexpr double kColorAreaTailShare = 0.3;     // Schweif: Anteil am Umfang
inline constexpr double kColorAreaTailMax = 1200;      // Schweif höchstens so lang (Pixel)
inline constexpr double kColorAreaGlowSigma = 8;       // Gauss-Unschärfe des Grundscheins
inline constexpr double kColorAreaGlowOpacity = 0.6;   // Deckkraft des Grundscheins
inline constexpr double kColorAreaLightSpacing = 3;    // Abstand der Lichtpunkte auf der Randlinie
inline constexpr int kColorAreaLightMax = 400;         // höchstens so viele Lichtpunkte
inline constexpr double kColorAreaLightExtra = 14;     // Radius eines Lichtpunkts: b/2 + 14
inline constexpr double kColorAreaLightOpacity = 0.35; // Deckkraft am Kopf, fällt mit (1 − u)²
// Eine Runde des Lichtlaufs dauert kOrbitMs (6 s, reglerstate.h).

// Rechteck mit gleich gerundeten Ecken; r ist schon auf die halbe kürzere Seite begrenzt
struct RoundedBox
{
    double x = 0;
    double y = 0;
    double width = 0;
    double height = 0;
    double radius = 0;

    bool isEmpty() const { return width <= 0 || height <= 0; }
    bool operator==(const RoundedBox &) const = default;
};

struct ColorAreaGeometry
{
    RoundedBox outer;   // Umriss aussen: Kasten mit r' = min(radius, halbe kürzere Seite)
    RoundedBox opening; // nur bei Rahmen: um b nach innen versetzt, Eckradius max(r' − b, 0); sonst leer
    bool hasOpening = false;
    RoundedBox line;    // Randlinie: bei Rahmen Mittellinie (b/2 nach innen), bei Fläche der Umriss
    double border = 0;  // b = min(border, halbe kürzere Seite), Breite des Strichs für den Grundschein
};

// Ein Lichtpunkt des Lichtlaufs: Mitte, Radius des radialen Verlaufs und Deckkraft
struct ColorAreaLight
{
    double x = 0;
    double y = 0;
    double radius = 0;
    double opacity = 0;
};

ColorAreaGeometry colorAreaGeometry(double width, double height, ColorAreaShape shape, int border, int radius);

// Umfang des gerundeten Rechtecks (Bogenlänge einer Runde)
double roundedBoxPerimeter(const RoundedBox &box);
// Punkt bei Bogenlänge s im Uhrzeigersinn; s = 0 ist das linke Ende der oberen Geraden. s wird
// modulo Umfang genommen (auch negativ). Leerer Kasten: linke obere Ecke.
QPointF roundedBoxPoint(const RoundedBox &box, double s);

// Lichtpunkte des Lichtlaufs bei Phase 0 bis unter 1 (orbitPhase): Kopf bei phase × Umfang,
// Schweif min(30 % des Umfangs, 1200) gegen den Uhrzeigersinn dahinter, Punkte im Abstand von 3 px
// (höchstens 400), Deckkraft 0,35 × (1 − u)² mit u = 0 am Kopf bis 1 am Schweifende. Reihenfolge
// zum Zeichnen: Schweifende zuerst, Kopf zuletzt. Leerer Umriss: keine Punkte.
QList<ColorAreaLight> colorAreaLights(const ColorAreaGeometry &geometry, double phase);

} // namespace dss
