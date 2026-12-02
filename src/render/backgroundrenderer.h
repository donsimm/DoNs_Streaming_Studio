#pragma once

#include "backgroundfiles.h"
#include "overlay.h"
#include "reglerstate.h"

#include <QHash>
#include <QImage>
#include <QObject>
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
// Gezeichnet wird in ein QImage in Grösse des Kastens (Pixel des Overlays); neu nur bei Änderung
// und während eines Übergangs, sonst wird das fertige Bild wieder verwendet.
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

    // Farbton am Regler jetzt: bei «vote» mit Stimme aus dem Übergang, sonst der Farbton der Quelle.
    double currentHue(const dss::BackgroundProperties &background) const;
    bool transitionRunning() const;

    // Monotone Uhr des ReglerState in Millisekunden; Tests ersetzen sie.
    using Clock = dss::ReglerState::Clock;
    void setClock(Clock clock);

    // Bild einer Quelle in Grösse ihres Kastens beim Farbton hue (ARGB32 vormultipliziert).
    QImage render(const dss::Source &source, double hue) const;

    static constexpr int kTransitionFrameMs = 33; // 30 Bilder/s während eines Übergangs

signals:
    // Das Bild hat sich geändert: neue Bilder, neue Stimme, während eines Übergangs je Bild.
    void changed();

private:
    enum ImageIndex { kImage, kWaves, kGlow, kImageCount };

    // Bilder in Grösse des Kastens (cover), je Quelle einmal je Grösse und Stand der Bilder
    struct Prepared
    {
        QSize size;
        quint64 serial = 0;
        QImage ground; // Grundfarbe und bild.jpg
        QImage waves;
        QImage glow;
    };
    struct Drawn
    {
        QSize size;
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
    const Prepared &prepared(const dss::Source &source) const;
    void onFrame();

    std::array<QImage, kImageCount> m_images;
    std::array<QString, kImageCount> m_loadedSha;
    quint64 m_serial = 1; // zählt bei jeder Änderung der Bilder

    dss::ReglerState m_ownRegler;
    dss::ReglerState *m_regler = &m_ownRegler;

    QTimer m_frameTimer;
    mutable QHash<QUuid, Entry> m_entries;
};
