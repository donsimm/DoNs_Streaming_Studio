#pragma once

#include "youtubeendpoints.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QUrlQuery>

#include <functional>

#include "eventbus.h"

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

// Live-Chat von YouTube lesen (P16 A11, Plan 6, «Live-Chat»). Nur GET, nichts wird gesendet.
//
// Ablauf:
// - Suche: liveBroadcasts.list (part=snippet, broadcastStatus=active, broadcastType=all) beim Start,
//   bei twitch.stream_online auf dem Fluss und alle Timing::searchInterval, solange kein aktiver
//   Stream da ist. Aus dem ersten Treffer kommt snippet.liveChatId.
// - Chat: liveChatMessages.list (part=snippet,authorDetails, pageToken = nextPageToken der letzten
//   Antwort). Nächste Abfrage frühestens nach pollingIntervalMillis und nie schneller, als das
//   Kontingent erlaubt (YouTubeQuota::pollInterval). Die erste Antwort nach dem Verbinden liefert
//   ältere Nachrichten: davon nur die der letzten Timing::backlogSeconds (Entscheid Lotse 13).
// - Arten → Fluss (eventtypes.h): textMessageEvent, superChatEvent → youtube.chat_message;
//   messageDeletedEvent → youtube.message_deleted; userBannedEvent → youtube.user_banned. Andere Arten
//   übergeht er. Dieselbe Nachricht (id) geht nur einmal auf den Fluss.
// - Ende des Chats (offlineAt in der Antwort, chatEndedEvent, Fehler liveChatEnded oder
//   liveChatNotFound) → zurück zur Suche.
// - Kontingent: vor jedem Aufruf gebucht. Bei 95 % oder quotaExceeded von Google hält er bis zum
//   Tageswechsel an (Zustand QuotaStop) und macht dann weiter.
// - 401: einmal YouTubeAuth::renew, dann derselbe Aufruf neu. Netz- und Serverfehler: neuer Versuch
//   nach 2 s, danach doppelt so lang bis 60 s, ±20 % Zufall.
// - Nie im Protokoll oder in Meldungen: Access-Token, pageToken, Texte der Zuschauer.
//
// Entscheid A11: Abfrage mit liveChatMessages.list statt streamList. streamList ist laut Recherche
// ein Server-Streaming über gRPC (Recherche Thema 4, [belegt]); dafür bräuchte der Kern gRPC und
// Protobuf (neue Pakete, Plan 14: keine). Ob es auch über einfaches HTTP geht, ist ohne Netz nicht
// prüfbar ([OFFEN]). Das Kontingent bleibt mit der Abfrage in der Grenze, weil der Abstand nach
// dem Restkontingent wächst.
//
// Entscheid A11: Suche mit broadcastStatus=active ohne mine=true. Laut Doku von liveBroadcasts.list
// ist genau einer der Filter id, mine, broadcastStatus erlaubt (Recherche Thema 4: «schliessen sich
// gegenseitig aus»); broadcastStatus gilt für die Sendungen des angemeldeten Kanals. broadcastType=all,
// weil der Standard «event» die Sendung «Jetzt live gehen» (persistent) auslässt [Wissen].
//
// Quellen (A11 ohne Netz; Recherche build/vorlage-p16/recherche-apis.md, Thema 4; Werte mit [Wissen]
// vor dem ersten echten Stream an der Quelle prüfen):
//   https://developers.google.com/youtube/v3/live/docs/liveBroadcasts/list (broadcastStatus,
//     broadcastType, snippet.liveChatId)
//   https://developers.google.com/youtube/v3/live/docs/liveChatMessages/list (pageToken, nextPageToken,
//     pollingIntervalMillis, offlineAt, Fehler liveChatEnded, liveChatNotFound, liveChatDisabled,
//     rateLimitExceeded)
//   https://developers.google.com/youtube/v3/live/docs/liveChatMessages (snippet.type, publishedAt,
//     textMessageDetails, superChatDetails.amountDisplayString und userComment,
//     messageDeletedDetails.deletedMessageId, userBannedDetails.banType und banDurationSeconds,
//     authorDetails.channelId, displayName, isChatOwner, isChatModerator, isChatSponsor, isVerified)
//   https://developers.google.com/youtube/v3/live/docs/liveChatMessages/streamList
//   https://developers.google.com/youtube/data/live/streaming-live-chat (streamList über gRPC)
//   https://developers.google.com/youtube/v3/docs/errors (quotaExceeded, 403)

namespace dss::youtube {

class YouTubeAuth;
class YouTubeQuota;

class YouTubeLiveChat : public QObject
{
    Q_OBJECT

public:
    // Off: nicht gestartet. NoLogin: nicht angemeldet oder Anmeldung abgelaufen. Searching: kein
    // aktiver Stream, Suche läuft. Live: Chat wird gelesen. QuotaStop: Kontingent für heute
    // aufgebraucht. Error: Fehler, neuer Versuch läuft.
    enum class State { Off, NoLogin, Searching, Live, QuotaStop, Error };

    // Zeiten in ms; die Tests kürzen sie.
    struct Timing
    {
        int searchInterval = 2 * 60 * 1000;
        int backlogSeconds = 60;
        int retryMin = 2000;
        int retryMax = 60000;
        int requestTimeout = 15000;
        int minPollInterval = 1000; // fehlt pollingIntervalMillis, so lange mindestens
    };

    // auth, quota und bus gehören dem Aufrufer und leben länger als diese Instanz.
    YouTubeLiveChat(QNetworkAccessManager *network, YouTubeAuth *auth, YouTubeQuota *quota, events::EventBus *bus,
                    QObject *parent = nullptr);
    YouTubeLiveChat(QNetworkAccessManager *network, YouTubeAuth *auth, YouTubeQuota *quota, events::EventBus *bus,
                    const Timing &timing, QObject *parent = nullptr);
    ~YouTubeLiveChat() override;

    void setEndpoints(const Endpoints &endpoints) { m_endpoints = endpoints; }

    void start();
    void stop();
    // Sofort suchen (twitch.stream_online); wirkt nur im Zustand Searching.
    void searchNow();

    State state() const { return m_state; }
    // Beschreibung auf Deutsch; leer, wenn alles in Ordnung ist.
    QString message() const { return m_message; }
    QString liveChatId() const { return m_liveChatId; }
    // Titel der gefundenen Sendung; leer ohne aktiven Stream.
    QString broadcastTitle() const { return m_broadcastTitle; }

    // Umsetzen einer Nachricht der Data API in ein Ereignis; false, wenn die Art nicht auf den Fluss
    // geht. Öffentlich für die Tests.
    static bool eventFromItem(const QJsonObject &item, events::Event *event);

signals:
    // Zustand, Meldung oder Sendung haben sich geändert.
    void changed();

private:
    enum class Step { None, Search, Poll };

    void setState(State state, const QString &message);
    void schedule(Step step, qint64 delayMs);
    void run(Step step);
    // Bucht die Kosten; false (Zustand QuotaStop, step wartet auf den Tageswechsel), wenn das
    // Kontingent es nicht mehr erlaubt.
    bool chargeOrStop(Step step, int units);
    QNetworkReply *get(const QString &path, const QUrlQuery &query);
    void search();
    void onSearchReply(QNetworkReply *reply);
    void poll();
    void onPollReply(QNetworkReply *reply);
    void chatEnded(const char *reason);
    void quotaStop(Step step);
    void handleError(QNetworkReply *reply, int status, const QJsonObject &body, Step step);
    void retry(Step step, const QString &cause);
    // true, wenn eine Nachricht das Ende des Chats meldet (chatEndedEvent).
    bool publishItems(const QJsonArray &items, bool firstPage);
    void rememberId(const QString &id);

    QNetworkAccessManager *m_network;
    YouTubeAuth *m_auth;
    YouTubeQuota *m_quota;
    events::EventBus *m_bus;
    Timing m_timing;
    Endpoints m_endpoints = Endpoints::google();

    State m_state = State::Off;
    QString m_message;
    bool m_running = false;

    QString m_liveChatId;
    QString m_broadcastTitle;
    QString m_pageToken;
    bool m_firstPage = true;
    bool m_renewed = false; // 401 schon einmal mit renew beantwortet
    int m_retryAttempt = 0;

    QTimer *m_timer;
    Step m_next = Step::None;
    QPointer<QNetworkReply> m_reply;
    // Zählt Aufträge; eine Antwort zu einem älteren Auftrag (vor stop) zählt nicht mehr.
    quint64 m_generation = 0;

    QSet<QString> m_seen;
    QList<QString> m_seenOrder;

    events::Subscription m_onlineSubscription;
};

} // namespace dss::youtube
