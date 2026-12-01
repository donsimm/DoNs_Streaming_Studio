#pragma once

#include "overlay.h"
#include "protocol.h"

#include <QCache>
#include <QElapsedTimer>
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
    // Ein Bild ist neu da: neu zeichnen, Takt prüfen.
    void imagesChanged();

    void paint(QPainter *painter, const dss::Source &source) const;

signals:
    void changed();

private:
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
    QTimer m_timer;
};

namespace dss {

// Schatten eines Bildes (Plan 4.1): Schwarz mit Deckkraft alpha × Alpha des Inhalts nach einer
// Gauss-Unschärfe mit Standardabweichung sigma (getrennt waagrecht und senkrecht, Radius 3 σ),
// gleich gross wie content, ARGB32 vormultipliziert. Ohne Versatz.
QImage chatShadow(const QImage &content, double sigma, double alpha);

} // namespace dss
