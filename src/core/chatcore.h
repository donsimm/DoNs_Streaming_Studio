#pragma once

#include "chatfeed.h"
#include "chatlayout.h"
#include "emoteloader.h"
#include "eventbus.h"
#include "protocol.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QUuid>

#include <optional>

class QTimer;

namespace dss {
class OverlayStore;
}

// P16 A3: Chat-Quellen im Kern (Plan P16, 4.2 und 4.5). Hält je Chat-Quelle einen ChatFeed mit
// den Nachrichten vom Ereignisfluss, erkennt Emotes mit einem eigenen EmoteLoader (eigener
// Zwischenspeicher emotes-kern) und hält die Bilder, die eine Nachricht zeigt, im Arbeitsspeicher
// für den Overlay-Server (…/chat-bild/<key>). GIFs liegen nur im Arbeitsspeicher und nur, solange
// eine Nachricht sie zeigt. Ohne Chat-Quelle lädt der Kern nichts (kein Netz).
// P16 A5: rechnet je Quelle den fertigen Stand (Umbruch, was in den Kasten passt, Bildschlüssel)
// für overlay_chat (CoreService) und SSE chat (OverlayServer); docs/08, «Chat-Quelle».
class ChatCore : public QObject
{
    Q_OBJECT

public:
    struct Options
    {
        QString cacheDir; // dss::emoteCoreCacheDir(), im Test ein eigener Ordner
        dss::EmoteEndpoints endpoints = dss::EmoteEndpoints::standard();
        // P16 A5: Ordner der Plattform-Symbole (wie OverlayServer::Options::symbolDirs); ohne
        // Symboldatei zeigt die Nachricht kein Symbol
        QStringList symbolDirs;
    };

    // Bild für die Seite: Bytes wie vom Server, Typ aus den ersten Bytes
    struct Image
    {
        QByteArray bytes;
        QByteArray contentType;
        bool gif = false; // GIF aus dem Chat: die Seite speichert es nicht
    };

    // Takt, solange eine Nachricht ein- oder ausblendet (chatfeed.h, nextChangeMs)
    static constexpr int kTickMs = 30;

    ChatCore(dss::events::EventBus *bus, const dss::OverlayStore *store, const Options &options,
             QObject *parent = nullptr);
    ~ChatCore() override;

    // Twitch-ID des angemeldeten Kanals (Kanal-Listen von BTTV, 7TV, FFZ); nullopt = nur global.
    // Sind die Listen schon geladen, lädt der Kern sie mit der neuen ID neu.
    void setChannelId(const std::optional<QString> &channelId);

    // Schlüssel eines Bildes: SHA-256 der echten Adresse, hex (Plan P16, 4.5)
    static QString imageKey(const QString &url);
    // Bild zum Schlüssel, wenn eine Nachricht einer Chat-Quelle dieses Overlays es zeigt und es
    // geladen ist; sonst nullopt.
    std::optional<Image> image(const QUuid &overlayId, const QString &key);

    // Nachrichten einer Chat-Quelle (nullptr ohne diese Quelle) und Uhr des Kerns
    const dss::ChatFeed *feed(const QUuid &sourceId) const;
    qint64 nowMs() const { return m_clock.elapsed(); }

    // P16 A5: fertiger Stand aller Chat-Quellen (overlay_chat) bzw. der Quellen eines Overlays
    // (SSE chat), Alter auf jetzt gerechnet
    QList<dss::ChatSourceInfo> sources();
    QList<dss::ChatSourceInfo> sources(const QUuid &overlayId);
    // Daten für die Seite (SSE chat): {"sources": {"<quelle>": {"messages": […]}}}, ohne images;
    // leer ohne Chat-Quelle
    QJsonObject pageData(const QUuid &overlayId);
    // Nach Änderungen an den Overlays (Kasten, Schrift, Grösse, Quelle neu oder gelöscht)
    void overlaysChanged();

    // P16 A9, Probelauf (get_demo_emotes): Namen der globalen Emotes von BTTV, 7TV und FFZ, wie sie
    // der Index erkennt, animierte zuerst, ohne Zero-Width, höchstens kDemoEmoteNames. Startet das
    // Laden der Listen, wenn es eine Chat-Quelle gibt; bis sie da sind, leer.
    static constexpr int kDemoEmoteNames = 40;
    QStringList demoEmoteNames();

signals:
    // P16 A5: der Stand der Chat-Quellen dieses Overlays hat sich geändert (nicht bei blossem
    // Altern: Ein- und Ausblenden rechnen die Zeichner aus age_ms)
    void changed(const QUuid &overlayId);

private:
    struct Feed
    {
        QUuid overlayId;
        dss::ChatFeed feed;
        dss::Source source;    // Kasten und Eigenschaften (Umbruch)
        dss::ChatSourceInfo state; // zuletzt gerechneter Stand, Alter 0 (arrivedMs in ageMs)
    };
    struct Entry
    {
        bool gif = false;
        bool loaded = false;
        QByteArray bytes; // leer nach loaded: nicht geladen
    };

    void onEvent(const dss::events::Event &event);
    bool syncFeeds();
    void startLists();
    void updateImages();
    void onLoaded(const QString &url, const QByteArray &bytes);
    void schedule();
    void tick();
    // P16 A5: Stand aller Quellen neu rechnen; changed() für jedes Overlay, dessen Stand anders ist
    void refresh();
    dss::ChatSourceInfo layoutSource(const Feed &f);
    const dss::ChatFont *font(const QString &reference);
    QSize gifSize(const QString &url) const;
    bool emoteReady(const dss::Emote &emote) const; // Bild im Arbeitsspeicher (P16 N1)

    const dss::OverlayStore *m_store;
    QStringList m_symbolDirs;
    QHash<QString, dss::ChatFont> m_fonts; // gelesene Schriften nach Verweis media/…
    QSet<QString> m_badFonts;              // nicht lesbar, nur einmal ins Protokoll
    QSet<QUuid> m_dirty;                   // Overlays mit gelöschter Chat-Quelle (refresh)
    dss::EmoteLoader *m_loader;
    dss::events::Subscription m_subscription;
    QTimer *m_timer;
    QElapsedTimer m_clock;
    std::optional<QString> m_channelId;
    bool m_listsStarted = false;
    dss::EmoteIndex m_index;
    QHash<QUuid, Feed> m_feeds;                 // je Chat-Quelle
    QHash<QString, Entry> m_images;             // Schlüssel → Bild, nur was eine Nachricht zeigt
    QHash<QUuid, QSet<QString>> m_overlayImages; // Overlay → Schlüssel seiner Nachrichten
};
