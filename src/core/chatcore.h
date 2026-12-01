#pragma once

#include "chatfeed.h"
#include "emoteloader.h"
#include "eventbus.h"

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
class ChatCore : public QObject
{
    Q_OBJECT

public:
    struct Options
    {
        QString cacheDir; // dss::emoteCoreCacheDir(), im Test ein eigener Ordner
        dss::EmoteEndpoints endpoints = dss::EmoteEndpoints::standard();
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

    // Für A5: Nachrichten einer Chat-Quelle (nullptr ohne diese Quelle) und Uhr des Kerns
    const dss::ChatFeed *feed(const QUuid &sourceId) const;
    qint64 nowMs() const { return m_clock.elapsed(); }

private:
    struct Feed
    {
        QUuid overlayId;
        dss::ChatFeed feed;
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

    const dss::OverlayStore *m_store;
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
