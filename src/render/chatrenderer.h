#pragma once

#include "overlay.h"
#include "protocol.h"

#include <QCache>
#include <QColor>
#include <QElapsedTimer>
#include <QFont>
#include <QHash>
#include <QImage>
#include <QMap>
#include <QObject>
#include <QTimer>
#include <QUuid>

#include <functional>

class QPainter;

// Bilder der Emotes und GIFs für den Zeichner der Quelle «Chat». Das Fenster gibt sie (Dekodieren
// mit dss::EmoteImages, src/app/overlaychatimages.h), Tests eigene. Schlüssel ist die echte Adresse
// (ChatSourceInfo::images).
class ChatImageSource
{
public:
    virtual ~ChatImageSource() = default;
    // Bild zur Adresse url zum Zeitpunkt clockMs der gemeinsamen Uhr; nullptr = noch nicht da.
    // Der Zeiger gilt bis zum nächsten neuen Bild (ChatRenderer::imagesChanged).
    virtual const QImage *chatFrame(const QString &url, qint64 clockMs) const = 0;
    // Mehr als ein Bild: braucht den Takt.
    virtual bool chatAnimated(const QString &url) const = 0;
};

// Zeichner der Art «chat» im Editor (P16 A6, Plan 4.1). Zeichnet den fertigen Stand des Kerns
// (overlay_chat, K-04: nie selbst umbrechen): Kopfzeile mit Symbol und Name, Textzeilen, Emotes
// (animiert, Zero-Width über dem vorigen), GIFs, Schatten, Einblenden, Ausblenden und Nachrücken
// nach den Formeln aus dss_common (K-06, gleiche in web/chat.js). Fehlt ein Bild noch, bleibt sein
// Platz frei. SourceRenderer ruft paint mit dem Maler in der Ecke des ungedrehten Kastens der Quelle
// (Breite × Höhe der Quelle). Solange sich etwas bewegt, meldet er alle kTickMs changed().
// P16 N2 (Mangel M1): Jede Nachricht wird einmal mit ihrem Schatten in ein eigenes Bild gezeichnet
// (ohne animierte Bilder); je Bild der Leinwand werden nur diese Bilder mit ihrer Deckkraft und Lage
// zusammengesetzt, die animierten Bilder kommen mit ihrem Schatten je Bild dazu. Das Nachrücken
// läuft dafür auf ganzen Pixeln, und während es läuft, bleibt das Bild einer Nachricht auch bei
// anderem Bruchteil der Oberkante (höchstens 0,5 px daneben; in Ruhe werden je Bild höchstens zwei
// Nachrichten wieder genau, bis alle es sind). Vorher entstand der
// Schatten der ganzen Quelle bei jedem Bild neu (Debug-Bau 104 ms je Bild für 520 × 1000).
class ChatRenderer : public QObject
{
    Q_OBJECT

public:
    // Takt der Bewegung, wie die Emotes im Reiter «Chat-Bot» (kEmoteTickMs, Plan 4.5)
    static constexpr int kTickMs = 30;

    explicit ChatRenderer(QObject *parent = nullptr);

    // Datenordner des Kerns (Schriften media/…).
    void setDataDir(const QString &dir);
    // Symbole der Plattformen (symbolPath im Fenster, im Test eigene Dateien).
    void setSymbolFiles(const QString &twitch, const QString &youtube);
    // nullptr = keine Bilder (Platz bleibt frei).
    void setImages(const ChatImageSource *images);
    // Uhr in ms (Alter der Nachrichten, Animation); Standard: ab dem Bau des Zeichners. Für Tests.
    void setClock(std::function<qint64()> clock);

    // Stand aller Chat-Quellen; age_ms gilt ab diesem Aufruf und läuft mit der Uhr weiter.
    void setSources(const QList<dss::ChatSourceInfo> &sources);
    // Alle Adressen der Bilder im Stand (true = GIF), für das Laden im Fenster.
    QMap<QString, bool> imageUrls() const;
    // Ein Bild ist neu da oder verworfen: neu zeichnen, Takt prüfen. Nachrichten werden nur neu
    // gezeichnet, wenn sich eines ihrer Bilder geändert hat.
    void imagesChanged();

    void paint(QPainter *painter, const dss::Source &source) const;

    // Für Prüfungen (P16 N2): Zahl der seit dem Bau neu gezeichneten Bilder je Nachricht.
    int messageImagesDrawn() const { return m_messageImagesDrawn; }

signals:
    void changed();

private:
    // Animiertes Bild einer Nachricht (Emote oder GIF), Lage relativ zur Oberkante der Nachricht
    struct MovingImage
    {
        QString url;
        QRectF rect;
    };
    // Bild einer Nachricht ohne animierte Bilder, Ursprung (−kPad, Oberkante abgerundet − kPad)
    struct MessageImage
    {
        dss::ChatMessageInfo info; // ohne top, age_ms und fade_at_ms
        QList<const QImage *> images; // imageState beim Zeichnen
        double frac = 0;           // Bruchteil der Oberkante
        QRect clip;                // Kasten der Quelle im Bild
        double boxTop = 0;         // Kasten der Quelle relativ zur Oberkante der Nachricht
        double boxBottom = 0;
        QImage content;
        QImage shadow; // ohne Versatz; leer ohne Schatten
        QList<MovingImage> moving;
    };
    struct SourceCache
    {
        dss::ChatProperties chat;
        QSize size;
        QHash<QString, MessageImage> messages; // nach Kennung der Nachricht
    };
    struct Fonts
    {
        QFont text;
        QFont name;
        QColor textColor;
    };
    // Bild der Nachricht bei ganzzahligem Nachrücken rise; neu nur, wenn sich die Nachricht ändert
    // oder (in Ruhe) Bruchteil der Lage oder Anschnitt am Kasten
    // refineBudget: wie viele ungenaue Bilder in Ruhe noch genau werden dürfen (zählt herunter)
    const MessageImage &messageImage(SourceCache &cache, const dss::ChatSourceInfo &info,
                                     const dss::ChatMessageInfo &message, int rise, const Fonts &fonts,
                                     int *refineBudget) const;
    // Stand der Bilder einer Nachricht: je Emote und GIF das stehende Bild (nullptr = fehlt) oder
    // eine Marke für animiert; ändert er sich, wird die Nachricht neu gezeichnet
    QList<const QImage *> imageState(const dss::ChatSourceInfo &info, const dss::ChatMessageInfo &message) const;
    // Schatten eines animierten Bildes, Ursprung (−kPad, −kPad) ab der abgerundeten Ecke von rect
    QImage imageShadow(const QImage *frame, const QRectF &rect) const;

    struct FontEntry
    {
        QString family;
        int weight = 400;
        bool italic = false;
    };
    struct SymbolEntry
    {
        QImage image; // leer = Datei fehlt oder nicht lesbar
        QRectF rect;  // relativ zur Ecke der Nachricht (chatIconRect)
    };
    const FontEntry *font(const QString &reference) const;
    const SymbolEntry &symbol(const QString &platform, double iconSize) const;
    void drawImage(QPainter *painter, const QString &url, const QRectF &rect, qint64 clockMs) const;
    const QImage *scaled(const QImage *frame, const QSizeF &size) const;
    qint64 age(const dss::ChatMessageInfo &message) const;
    void schedule();
    void onTick();

    QString m_dataDir;
    QString m_twitchSymbol;
    QString m_youtubeSymbol;
    const ChatImageSource *m_images = nullptr;
    std::function<qint64()> m_clock;
    QElapsedTimer m_started;
    QHash<QUuid, dss::ChatSourceInfo> m_sources; // nach Kennung der Quelle
    qint64 m_received = 0;                      // Uhr bei setSources
    mutable QHash<QString, FontEntry> m_fonts;  // nach Verweis media/…, leere Familie = nicht lesbar
    mutable QHash<QString, SymbolEntry> m_symbols; // nach Plattform und Grösse
    mutable QCache<QString, QImage> m_scaled;   // skalierte Bilder je Bild und Grösse
    mutable QHash<QUuid, SourceCache> m_cache;  // Bilder je Nachricht, nach Kennung der Quelle
    mutable QCache<QString, QImage> m_imageShadows; // Schatten animierter Bilder je Bild und Lage
    mutable int m_messageImagesDrawn = 0;
    mutable bool m_refinePending = false; // in Ruhe noch ungenaue Bilder (messageImage)
    mutable QTimer m_timer; // paint stellt ihn, solange Bilder ungenau sind
    qint64 m_nextTick = -1; // geplanter Takt (m_started), -1 = kein Takt
};

namespace dss {

// Schatten eines Bildes (Plan 4.1): Schwarz mit Deckkraft alpha × Alpha des Inhalts nach einer
// Gauss-Unschärfe mit Standardabweichung sigma (getrennt waagrecht und senkrecht, Radius 3 σ),
// gleich gross wie content, ARGB32 vormultipliziert. Ohne Versatz.
QImage chatShadow(const QImage &content, double sigma, double alpha);

} // namespace dss
