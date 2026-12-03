#pragma once

#include "colorarea.h"
#include "overlay.h"
#include "reglerstate.h"

#include <QColor>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QSize>
#include <QTimer>
#include <QUuid>

#include <array>

class QPainter;
class QPainterPath;

// Zeichner der Art «color_area» im Editor (P17 F2, Plan Abschnitte 5.1 bis 5.3; gleiches Bild wie
// web/farbflaeche.js, K-07). Von unten nach oben:
//   1. Grundschein (nur mit Glow): Strich der Breite b auf der Randlinie, Gauss-Unschärfe σ 8,
//      Deckkraft 60 %, in der Öffnung entfernt. Die Maske entsteht nur bei neuer Grösse, Form, Rand
//      oder Radius und wird je Farbstufe eingefärbt.
//   2. Fläche oder Rahmen (Umriss aussen minus Öffnung, gerade-ungerade-Füllung) in der Farbe des
//      Reglers (barColor(stepHue), ohne Stimme und Durchlauf 195°).
//   3. Lichtlauf (nur mit Glow): Lichtpunkte aus dss::colorAreaLights mit radialem Verlauf in der
//      aufgehellten Farbe (OKLCH L 0,90, C 0,10), in der Öffnung entfernt. Gezeichnet auf einer Ebene
//      nur im Bereich der Lichtpunkte und in Gerätepixeln (P17 N2).
// Der Glow reicht bis kColorAreaGlowMargin über den Kasten hinaus; SourceRenderer beschneidet diese
// Art nicht am Kasten. Mit Glow meldet der Zeichner 30-mal je Sekunde changed(), ohne Glow nur bei
// neuer Farbstufe. SourceRenderer ruft paint mit dem Maler in der Ecke des ungedrehten Kastens.
class ColorAreaRenderer : public QObject
{
    Q_OBJECT

public:
    explicit ColorAreaRenderer(QObject *parent = nullptr);

    void paint(QPainter *painter, const dss::Source &source) const;

    // Den Farbton und die Phase des Lichtlaufs liest der Zeichner nur aus dem ReglerState (Plan 3.4).
    // Ohne Aufruf nutzt er einen eigenen; SourceRenderer gibt den gemeinsamen aller Zeichner, der
    // länger leben muss.
    void setRegler(dss::ReglerState *regler);
    const dss::ReglerState &regler() const { return *m_regler; }

    // Farbton der Fläche jetzt: Farbstufe des Reglers, ohne Stimme und Durchlauf kColorAreaDefaultHue
    double currentHue() const;

    // Farbe der Fläche (Füllung des Reglers) und des Lichtlaufs (aufgehellt) für einen Farbton
    static QColor areaColor(double hue);
    static QColor lightColor(double hue);

    static constexpr int kFrameMs = 33; // 30 Bilder/s mit Glow
    static constexpr double kLightLightness = 0.90;
    static constexpr double kLightChroma = 0.10;

signals:
    // Neues Bild: mit Glow je Takt, ohne Glow bei neuer Farbstufe
    void changed();

private:
    // Grundschein einer Quelle: Maske (Schwarz mit Alpha) und je Farbe eingefärbt, beide in Grösse
    // des Kastens plus kColorAreaGlowMargin auf jeder Seite
    struct Glow
    {
        QSize size;
        dss::ColorAreaProperties colorArea;
        QImage mask;
        QRgb color = 0;
        QImage colored;
    };

    const QImage &glowImage(const dss::Source &source, const dss::ColorAreaGeometry &g,
                            const QColor &color) const;
    // Lichtpunkt mit Radius in Gerätepixeln; Mitte bei (c + subX / kLightSub, c + subY / kLightSub)
    // mit c = lightSpriteCenter(radius)
    static constexpr int kLightSub = 4;
    static int lightSpriteCenter(double radius);
    const QImage &lightSprite(const QColor &color, double radius, int subX, int subY) const;
    void drawLights(QPainter *painter, const dss::ColorAreaGeometry &g, const QPainterPath &opening,
                    const QColor &color) const;
    void onTick();

    dss::ReglerState m_ownRegler;
    dss::ReglerState *m_regler = &m_ownRegler;

    mutable QHash<QUuid, Glow> m_glows;
    mutable QImage m_lightLayer; // Ebene des Lichtlaufs in Gerätepixeln, je Bild wieder verwendet (wächst nur)
    // ein Lichtpunkt je Bruchteil der Lage, neu bei anderer Farbe oder anderem Radius
    mutable std::array<QImage, kLightSub * kLightSub> m_lightSprites;
    mutable QRgb m_lightSpriteColor = 0;
    mutable double m_lightSpriteRadius = 0;
    mutable QTimer m_timer;      // paint stellt ihn, solange Glow gezeichnet wird oder der Regler läuft
    mutable bool m_glowDrawn = false;
    mutable double m_drawnHue = -1;
};
