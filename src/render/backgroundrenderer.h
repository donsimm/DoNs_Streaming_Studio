#pragma once

#include "backgroundfiles.h"
#include "overlay.h"
#include "reglerstate.h"

#include <QHash>
#include <QImage>
#include <QObject>
#include <QPointF>
#include <QSize>
#include <QTimer>
#include <QUuid>

#include <array>
#include <functional>
#include <optional>

class QPainter;

namespace dss {
class CoreClient;
}

// Zeichner der Art «background» im Editor (P16 B3, Plan Abschnitt 5.2; gleiches Bild wie
// web/hintergrund.js, K-07). Ebenen von unten nach oben:
//   1. Grundfarbe #0d0b0a, darüber bild.jpg mit «cover» in den Kasten
//   2. drei Farbschichten mit Verlauf 60° (Stopps aus backgroundcolors.h), je durch ihre Maske
//      beschnitten (DestinationIn) und gemischt mit Overlay, HardLight bzw. Screen
//   3. Farbleiste über die ganze Breite ganz unten, Regler mit Schatten, weissem Ring und Füllung
// Fehlt eines der drei Bilder (oder ist ungültig), bleiben Grundfarbe und Leiste (Plan 5.1).
// P17 B3 (Plan 6): Ebenen 1 und 2 liegen als QImage in Grösse des Kastens (Pixel des Overlays) im
// Zwischenspeicher, je Farbstufe (ReglerState::stepHue, im Durchlauf 0,5°); neu nur bei neuer Stufe
// oder Änderung. Leiste und Regler (Ebene 3) zeichnet paint in jedem Bild direkt darüber, der
// Regler stufenlos (ReglerState::hue). Takt nur, solange ein Übergang oder der Durchlauf läuft.
// P17 N2: Zeigt der Maler verkleinert (Leinwand des Editors), liegen die Ebenen 1 und 2 nur in
// Gerätepixeln im Zwischenspeicher (Massstab auf 1/kLayerScaleSteps aufgerundet, höchstens 1).
// SourceRenderer ruft paint mit dem Maler in der Ecke des ungedrehten Kastens der Quelle.
class BackgroundRenderer : public QObject
{
    Q_OBJECT

public:
    explicit BackgroundRenderer(QObject *parent = nullptr);

    void paint(QPainter *painter, const dss::Source &source) const;

    // Bilder aus dem Ordner des Nutzers (dss::userBackgroundDir()) nach dem Stand des Kerns
    // (CoreClient::backgroundFiles()): geladen wird nur eine gültige Datei und nur, wenn sich ihre
    // Prüfsumme geändert hat; eine ungültige Datei gilt als fehlend.
    void setFiles(const QString &dir, const dss::BackgroundFilesInfo &info);
    // Bilder direkt (Tests); ein leeres Bild gilt als fehlend.
    void setImages(const QImage &image, const QImage &waves, const QImage &glow);
    bool hasImages() const;

    // P17 G3: Den Farbton liest der Zeichner nur aus dem ReglerState (Plan 3.4). Ohne Aufruf nutzt er
    // einen eigenen; SourceRenderer gibt den gemeinsamen aller Zeichner, der länger leben muss.
    void setRegler(dss::ReglerState *regler);
    const dss::ReglerState &regler() const { return *m_regler; }

    // Stand der Abstimmung (color_vote, Plan 3.3) in den ReglerState: hue leer = keine Stimme, dann
    // gilt der Farbton der Quelle. Der Übergang läuft von fromHue nach hue und ist beim Aufruf
    // elapsedMs alt.
    void setVote(std::optional<double> hue, double fromHue, qint64 elapsedMs);

    // P16 N2 (Mangel M2): Bilder (background_files, aus dir = userBackgroundDir()) und Farbwahl
    // (color_vote) folgen dem Stand des Kerns, jetzt und bei jeder Änderung. Ohne Stand (keine
    // Verbindung) bleibt der letzte; nach dem Verbinden schickt der Kern beides neu. client muss
    // länger leben als der Zeichner oder vorher die Verbindungen lösen (Qt löst sie beim Zerstören).
    void followCore(const dss::CoreClient *client, const QString &dir);

    // Farbton am Regler jetzt (stufenlos): bei «vote» mit Stimme aus dem Übergang, im Durchlauf aus
    // dem Durchlauf, sonst der Farbton der Quelle.
    double currentHue(const dss::BackgroundProperties &background) const;
    // P17 B3: Farbton der Schichten (Wellen, Glow) jetzt: wie currentHue, im Durchlauf in Stufen.
    double layerHue(const dss::BackgroundProperties &background) const;
    // Ein Übergang oder der Durchlauf läuft (dann der Takt kTransitionFrameMs)
    bool transitionRunning() const;

    // Monotone Uhr des ReglerState in Millisekunden; Tests ersetzen sie.
    using Clock = dss::ReglerState::Clock;
    void setClock(Clock clock);

    // Bild einer Quelle in Grösse ihres Kastens beim Farbton hue (ARGB32 vormultipliziert).
    QImage render(const dss::Source &source, double hue) const;
    // P17 B3: wie render, Schichten bei layerHue, Leiste und Regler bei knobHue (so zeichnet paint).
    QImage render(const dss::Source &source, double layerHue, double knobHue) const;

    // Anzahl der gezeichneten Schichtbilder seit dem Start (Tests: Zwischenspeicher je Farbstufe)
    quint64 layerRenders() const { return m_layerRenders; }

    static constexpr int kTransitionFrameMs = 33; // 30 Bilder/s während eines Übergangs und im Durchlauf
    // Lage des Reglerschattens auf 1/kShadowSubpixel px gerundet, damit er je Lage zwischengespeichert
    // werden kann (Abweichung höchstens 1/32 px)
    static constexpr int kShadowSubpixel = 16;
    // P17 N2: Massstab der Schichten in paint (Gerätepixel) auf 1/kLayerScaleSteps aufgerundet
    static constexpr int kLayerScaleSteps = 8;

signals:
    // Das Bild hat sich geändert: neue Bilder, neue Stimme oder neuer Modus, während eines
    // Übergangs und im Durchlauf je Bild.
    void changed();

private:
    enum ImageIndex { kImage, kWaves, kGlow, kImageCount };

    // Bilder in Grösse des Kastens oder verkleinert (cover), je Quelle einmal je Grösse und Stand der Bilder
    struct Prepared
    {
        QSize size;
        quint64 serial = 0;
        QImage ground; // Grundfarbe und bild.jpg
        QImage waves;
        QImage glow;
    };
    // Schichten ohne Leiste und Regler, je Farbstufe
    struct Drawn
    {
        QSize size; // Pixel des Bildes (Kasten oder verkleinert)
        quint64 serial = 0;
        dss::BackgroundProperties background;
        double hue = -1;
        QImage image;
    };
    struct Entry
    {
        Prepared prepared;
        Drawn drawn;
    };

    Entry &entry(const dss::Source &source) const;
    const Prepared &prepared(const dss::Source &source, const QSize &size) const;
    QImage renderLayers(const dss::Source &source, double hue, const QSize &size) const;
    void paintBar(QPainter *painter, const QSize &box, int barHeight, double hue) const;
    const QImage &knobShadow(int barHeight, int side, double radius, double sigma,
                             const QPointF &center) const;
    void updateTimer();
    void onFrame();

    std::array<QImage, kImageCount> m_images;
    std::array<QString, kImageCount> m_loadedSha;
    quint64 m_serial = 1; // zählt bei jeder Änderung der Bilder

    dss::ReglerState m_ownRegler;
    dss::ReglerState *m_regler = &m_ownRegler;

    QTimer m_frameTimer;
    mutable QHash<QUuid, Entry> m_entries;
    mutable QHash<quint64, QImage> m_shadows; // Schatten des Reglers je Leistenhöhe und Lage
    mutable quint64 m_layerRenders = 0;
};
