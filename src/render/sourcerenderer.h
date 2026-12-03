#pragma once

#include "backgroundrenderer.h"
#include "canvasview.h"
#include "chatrenderer.h"
#include "colorarearenderer.h"
#include "imageorientation.h"
#include "overlay.h"
#include "sourcegeometry.h"

#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QThreadPool>
#include <QTimer>
#include <QUuid>

#include <chrono>
#include <map>
#include <memory>

class QPainter;

namespace dss {
class VideoPlayer;
struct VideoFrame;
}

// Zeichner der Leinwand im Editor (P09, Teil B, Schalter DSS_APP_RENDERER; seit P10-vor in
// dss_render, ohne Qt Widgets, auch für das Bild der Leinwand, overlayimage.h). Zeichnet die
// sichtbaren Quellen des gewählten Overlays in Zeichenreihenfolge mit Lage, Grösse und Drehung
// aus sourcegeometry.h. Bilder werden in einem Thread des Pools geladen, Videos in je einem
// eigenen Thread dekodiert (dss::VideoPlayer); im Thread der Oberfläche wird nur gezeichnet.
// Während ein Video läuft, meldet er 30 Mal pro Sekunde changed(), sonst nur bei Änderungen.
// Der Takt läuft nach geplanten Zeitpunkten (Beginn + n * 1/30 s), und jedes Video liefert das
// Bild für den geplanten Zeitpunkt (VideoPlayer::frameAt): So kommt bei 30 Bildern/s in jedem
// Takt genau ein neues Videobild, auch wenn der Timer um einige Millisekunden schwankt.
class SourceRenderer : public QObject
{
    Q_OBJECT

public:
    explicit SourceRenderer(QObject *parent = nullptr);
    ~SourceRenderer() override;

    // Datenordner des Kerns (hello.data_dir): dort liegen die Dateien der Quellen (media/…).
    void setDataDir(const QString &dir);

    // Gewähltes Overlay, nullptr = keines. Videos laufen ab der Wahl des Overlays
    // (Entscheid 10); sichtbar gewordene, neue oder geänderte Videos (Datei, Wiederholen,
    // Am Ende anhalten) beginnen von vorne. Verborgene Videos werden nicht dekodiert.
    void setOverlay(const dss::Overlay *overlay);

    // Zeichnet overlay; der Maler steht mit (0,0) in der Ecke der Fläche (CanvasFit) und ist
    // auf die Leinwand beschnitten. overlay darf von setOverlay abweichen (Vorschau beim Ziehen).
    void paint(QPainter *painter, const dss::Overlay &overlay, const dss::CanvasFit &fit) const;

    bool videoRunning() const { return m_timer.isActive(); }

    // Für Prüfungen und die Leistungsmessung.
    struct VideoInfo
    {
        QUuid sourceId;
        QString decoderName;
        double firstAlphaMean = -1.0;
        quint64 decoded = 0;
        quint64 late = 0;
        quint64 loops = 0;
        quint64 dropped = 0;
        bool hasFrame = false;
        int state = 0; // dss::VideoPlayer::State als int
        quint64 serial = 0; // zählt bei jedem neuen Bild (VideoPlayer::frameSerial)
    };
    QList<VideoInfo> videoInfo() const;
    bool imagesLoaded() const; // alle Bilder des Overlays geladen (oder mit Fehler)

    // P16: Zeichner der Arten chat und background; die Spuren geben ihnen hier ihre Laufdaten.
    // Ihr changed() geht als changed() weiter (P16 N2), zusammen mit dem der Farbfläche höchstens
    // einmal je kFrameGateMs (P17 N2): frei sofort, sonst am Ende des Abstands.
    ChatRenderer &chatRenderer() { return m_chat; }
    BackgroundRenderer &backgroundRenderer() { return m_background; }
    // P17 G2: Zeichner der Art color_area (Spur A)
    ColorAreaRenderer &colorAreaRenderer() { return m_colorArea; }
    // P17 G3: ein Stand des Reglers für alle Zeichner (Plan 3.4)
    dss::ReglerState &regler() { return m_regler; }

    static constexpr int kFrameGateMs = 33; // höchstens 30 Bilder/s aus Chat, Hintergrund und Farbfläche

signals:
    void changed();

private:
    struct ImageEntry
    {
        QImage image;
        bool loading = true;
    };
    struct VideoEntry
    {
        QString file;
        bool loop = false;
        bool holdAtEnd = false;
        std::unique_ptr<dss::VideoPlayer> player;
        std::shared_ptr<const dss::VideoFrame> frame; // gezeigtes Bild, im Takt nachgeführt
    };
    struct FontEntry
    {
        QString family;
        QList<dss::FontAxis> axes;
        QByteArray head;      // Tabelle 'head' der Datei, zum Vergleich mit der gewählten Schrift
        bool checked = false; // Vergleich schon gemacht (einmal je Datei)
    };

    QString mediaPath(const QString &reference) const;
    void requestImage(const QString &reference);
    FontEntry *font(const QString &reference) const; // lädt beim ersten Mal
    void onTick();
    void forwardChanged();
    void emitGatedFrame();
    // steps: Ausrichtung eines Videos aus seinen Metadaten (P10a); Bilder sind beim Laden schon
    // ausgerichtet.
    void drawImage(QPainter *painter, const QImage &image, const dss::Source &source,
                   const dss::OrientationSteps &steps = {}) const;
    void drawText(QPainter *painter, const dss::Source &source) const;

    QString m_dataDir;
    QUuid m_overlayId;
    QHash<QString, ImageEntry> m_images; // nach Verweis media/…
    std::map<QUuid, VideoEntry> m_videos; // nach Kennung der Quelle
    mutable QHash<QString, FontEntry> m_fonts; // nach Verweis media/…
    ChatRenderer m_chat;
    dss::ReglerState m_regler; // P17 G3, vor den Zeichnern, die ihn lesen
    BackgroundRenderer m_background;
    ColorAreaRenderer m_colorArea; // P17 G2
    void startTicks();
    void scheduleNextTick();

    QTimer m_timer; // einmalig, für jeden Takt neu gestellt
    std::chrono::steady_clock::time_point m_tickStart;
    qint64 m_tick = 0;
    QTimer m_frameGate;           // P17 N2: einmalig bis zum Ende des Abstands kFrameGateMs
    QElapsedTimer m_sinceGated;   // seit dem letzten weitergeleiteten changed()
    QThreadPool m_loader; // Bilder laden; der Destruktor wartet auf ihn
};
