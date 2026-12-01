// Live-Chat von YouTube (P16 A11) gegen den Testserver tests/youtubetestserver.h auf 127.0.0.1:
// Kontingent (Tag nach Pazifikzeit, 95 %, Abstand für 8 h), Umsetzen der Nachrichten in Ereignisse,
// Suche (beim Start, im Takt, bei twitch.stream_online), Lesen mit pageToken und
// pollingIntervalMillis, ältere Nachrichten der ersten Antwort, doppelte Nachrichten, Ende des Chats
// (offlineAt, chatEndedEvent, liveChatEnded, liveChatNotFound), 401 mit Erneuern, Netzfehler,
// quotaExceeded, Anhalten bei 95 %, ohne Anmeldung. Nur GET; kein Token, pageToken oder Text der
// Zuschauer im Protokoll.
//
// Anmeldung wie tst_youtubeanmeldung (Loopback gegen den Testserver, Ersatz für systemd-creds).

#include "eventbus.h"
#include "secretstore.h"
#include "youtubeauth.h"
#include "youtubelivechat.h"
#include "youtubequota.h"
#include "youtubetestserver.h"

#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using dss::SecretStore;
using dss::events::Event;
using dss::events::EventBus;
using dss::youtube::Endpoints;
using dss::youtube::YouTubeAuth;
using dss::youtube::YouTubeLiveChat;
using dss::youtube::YouTubeQuota;
using testhelp::YouTubeTestServer;

namespace {

constexpr int kWait = 10000;

QStringList g_messages;
QtMessageHandler g_previousHandler = nullptr;

void captureMessage(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    g_messages.append(message);
    if (g_previousHandler)
        g_previousHandler(type, context, message);
}

QDateTime utc(const char *iso)
{
    return QDateTime::fromString(QLatin1String(iso), Qt::ISODate).toUTC();
}

YouTubeAuth::Timing authTiming()
{
    YouTubeAuth::Timing timing;
    timing.retryMin = 50;
    timing.retryMax = 400;
    timing.requestTimeout = 5000;
    timing.loginTimeout = 20000;
    return timing;
}

YouTubeLiveChat::Timing chatTiming(int searchInterval = 300)
{
    YouTubeLiveChat::Timing timing;
    timing.searchInterval = searchInterval;
    timing.retryMin = 50;
    timing.retryMax = 400;
    timing.requestTimeout = 5000;
    timing.minPollInterval = 100;
    return timing;
}

// Ersatz für systemd-creds wie tst_youtubeanmeldung.
QString fakeCreds(const QString &dir)
{
    const QString path = dir + QStringLiteral("/ersatz-creds.sh");
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return {};
    f.write("#!/bin/sh\nif [ \"$3\" = encrypt ]; then exec base64 -w0; fi\nexec base64 -d \"$5\"\n");
    f.close();
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return path;
}

QJsonObject viewer(const char *id, const char *name)
{
    return YouTubeTestServer::author(QLatin1String(id), QLatin1String(name));
}

} // namespace

class TestYouTubeChat : public QObject
{
    Q_OBJECT

    QNetworkAccessManager m_network;
    QNetworkAccessManager m_browser;
    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<YouTubeTestServer> m_server;
    std::unique_ptr<SecretStore> m_store;
    std::unique_ptr<YouTubeAuth> m_auth;
    std::unique_ptr<YouTubeQuota> m_quota;
    std::unique_ptr<EventBus> m_bus;
    std::unique_ptr<YouTubeLiveChat> m_chat;
    dss::events::Subscription m_subscription;
    QList<Event> m_events;
    QStringList m_secrets;
    QStringList m_texts; // Texte der Zuschauer, dürfen nicht ins Protokoll

    std::unique_ptr<YouTubeLiveChat> makeChat(const YouTubeLiveChat::Timing &timing = chatTiming())
    {
        auto chat = std::make_unique<YouTubeLiveChat>(&m_network, m_auth.get(), m_quota.get(), m_bus.get(), timing);
        chat->setEndpoints(Endpoints::testServer(m_server->baseUrl()));
        return chat;
    }

    bool login()
    {
        m_auth->startLogin();
        if (!m_auth->pending())
            return false;
        QNetworkRequest request(m_auth->pending()->authorizationUrl);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        QNetworkReply *reply = m_browser.get(request);
        const bool done = QTest::qWaitFor([reply] { return reply->isFinished(); }, kWait);
        reply->deleteLater();
        if (!done)
            return false;
        return QTest::qWaitFor([this] { return m_auth->state() == YouTubeAuth::State::Ok; }, kWait);
    }

    // Sendung mit Chat und laufendem Lesen.
    bool goLive(const QString &chatId = QStringLiteral("chat-1"))
    {
        m_server->activeBroadcasts = {{QStringLiteral("sendung-1"), QStringLiteral("Teststream"), chatId}};
        if (!m_server->chats.contains(chatId))
            m_server->chats.insert(chatId, {});
        m_chat->start();
        return QTest::qWaitFor([this] { return m_chat->state() == YouTubeLiveChat::State::Live
                                               && m_server->count(QStringLiteral("/youtube/v3/liveChat/messages")) >= 1; },
                               kWait);
    }

    int apiCount() const
    {
        return m_server->count(QStringLiteral("/youtube/v3/liveBroadcasts"))
               + m_server->count(QStringLiteral("/youtube/v3/liveChat/messages"));
    }

    void addText(const char *id, const QJsonObject &author, const QString &text,
                 const QDateTime &published = QDateTime::currentDateTimeUtc(), const QString &chatId = QStringLiteral("chat-1"))
    {
        m_texts << text;
        m_server->addMessage(chatId, YouTubeTestServer::textItem(QLatin1String(id), author, text, published));
    }

    const Event *eventWithId(const QString &originId) const
    {
        for (const Event &e : m_events) {
            if (e.originId == originId)
                return &e;
        }
        return nullptr;
    }
    int countId(const QString &originId) const
    {
        int n = 0;
        for (const Event &e : m_events)
            n += e.originId == originId ? 1 : 0;
        return n;
    }

private slots:
    void initTestCase() { g_previousHandler = qInstallMessageHandler(captureMessage); }

    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_dir->isValid());
        m_server = std::make_unique<YouTubeTestServer>();
        QVERIFY(m_server->start());
        m_store = std::make_unique<SecretStore>(m_dir->filePath(QStringLiteral("youtube-token.cred")),
                                                QStringLiteral("dss-youtube-test"),
                                                SecretStore::Labels{QStringLiteral("YouTube-Token"), QStringLiteral("Anmeldung")},
                                                fakeCreds(m_dir->path()));
        m_auth = std::make_unique<YouTubeAuth>(&m_network, m_store.get(), authTiming());
        m_auth->setEndpoints(Endpoints::testServer(m_server->baseUrl()));
        m_auth->setClientId(m_server->clientId);
        // Grosse Grenze: Der Abstand folgt dann pollingIntervalMillis.
        m_quota = std::make_unique<YouTubeQuota>(100000000);
        connect(m_auth.get(), &YouTubeAuth::quotaUsed, this,
                [this](int units) { m_quota->charge(units, QDateTime::currentDateTimeUtc()); });
        m_bus = std::make_unique<EventBus>();
        m_events.clear();
        m_subscription = m_bus->subscribe(this, {QStringLiteral("youtube.")}, [this](const Event &e) { m_events.append(e); });
        m_chat = makeChat();
    }

    void cleanup()
    {
        m_secrets << m_server->secrets();
        for (const testhelp::YouTubeHttpRequest &r : m_server->log) {
            const QString page = r.queryValue(QStringLiteral("pageToken"));
            if (!page.isEmpty())
                m_secrets << page;
        }
        m_chat.reset();
        m_subscription.unsubscribe();
        m_bus.reset();
        m_auth.reset();
        m_store.reset();
        m_quota.reset();
        m_server.reset();
        m_dir.reset();
    }

    // Tag von Google: Mitternacht in America/Los_Angeles, im Winter UTC−8, im Sommer UTC−7.
    void quotaDay()
    {
        QCOMPARE(YouTubeQuota::pacificDay(utc("2026-12-02T07:59:59Z")), QDate(2026, 12, 1));
        QCOMPARE(YouTubeQuota::pacificDay(utc("2026-12-02T08:00:00Z")), QDate(2026, 12, 2));
        QCOMPARE(YouTubeQuota::pacificDay(utc("2026-07-01T06:59:59Z")), QDate(2026, 6, 30));
        QCOMPARE(YouTubeQuota::pacificDay(utc("2026-07-01T07:00:00Z")), QDate(2026, 7, 1));
        QCOMPARE(YouTubeQuota::nextReset(utc("2026-12-02T12:00:00Z")), utc("2026-12-03T08:00:00Z"));
        QCOMPARE(YouTubeQuota::nextReset(utc("2026-07-01T06:00:00Z")), utc("2026-07-01T07:00:00Z"));

        YouTubeQuota quota;
        QCOMPARE(quota.dailyLimit(), 10000);
        quota.charge(100, utc("2026-12-02T07:59:00Z"));
        QCOMPARE(quota.used(utc("2026-12-02T07:59:30Z")), 100);
        QCOMPARE(quota.used(utc("2026-12-02T08:00:00Z")), 0);
        quota.charge(5, utc("2026-12-02T08:00:00Z"));
        QCOMPARE(quota.used(utc("2026-12-02T08:00:01Z")), 5);
        QCOMPARE(quota.day(), QDate(2026, 12, 2));
    }

    // Anhalten bei 95 %, quotaExceeded bis zum Tageswechsel, Abstand für 8 h.
    void quotaStopAndInterval()
    {
        YouTubeQuota quota;
        const QDateTime morning = utc("2026-12-02T09:00:00Z"); // 01:00 Pazifikzeit
        QCOMPARE(quota.stopAt(), 9500);
        // 9500 Einheiten / 5 = 1900 Abfragen auf 8 h: alle 15 157 ms
        QCOMPARE(quota.pollInterval(2000, morning), qint64(28800000 / 1900));
        QCOMPARE(quota.pollInterval(20000, morning), qint64(20000));
        // Eine Stunde vor dem Tageswechsel reicht der Rest bis dahin.
        QCOMPARE(quota.pollInterval(1000, utc("2026-12-03T07:00:00Z")), qint64(3600000 / 1900));
        quota.charge(4750, morning);
        QCOMPARE(quota.pollInterval(2000, morning), qint64(28800000 / 950));

        quota.charge(4745, morning);
        QVERIFY(quota.allows(5, morning));
        QVERIFY(!quota.allows(6, morning));
        QVERIFY(!quota.stopped(morning));
        quota.charge(5, morning);
        QVERIFY(quota.stopped(morning));
        QVERIFY(!quota.allows(1, morning));
        // Ohne Rest: warten bis zum Tageswechsel
        QCOMPARE(quota.pollInterval(2000, morning), morning.msecsTo(utc("2026-12-03T08:00:00Z")));
        const QDateTime nextDay = utc("2026-12-03T08:00:01Z");
        QVERIFY(!quota.stopped(nextDay));
        QVERIFY(quota.allows(5, nextDay));

        quota.markExceeded(nextDay);
        QVERIFY(quota.stopped(nextDay));
        QVERIFY(quota.exceededFlag());
        QVERIFY(!quota.stopped(utc("2026-12-04T08:00:00Z")));

        quota.restore(QDate(2026, 12, 4), 9000, false);
        QCOMPARE(quota.used(utc("2026-12-04T12:00:00Z")), 9000);
        QCOMPARE(quota.used(utc("2026-12-05T12:00:00Z")), 0);
        quota.setDailyLimit(0);
        QCOMPARE(quota.dailyLimit(), 1);
    }

    // Arten der Data API → Ereignisse, gültig für den Fluss.
    void itemsToEvents()
    {
        const QDateTime published = utc("2026-12-02T10:00:00.250Z");
        const QJsonObject owner = YouTubeTestServer::author(QStringLiteral("UCkanal"), QStringLiteral("Kanal"), true, true, false, true);
        const QJsonObject member = YouTubeTestServer::author(QStringLiteral("UCanna"), QStringLiteral("Anna Ä"), false, false, true);

        Event e;
        QVERIFY(YouTubeLiveChat::eventFromItem(YouTubeTestServer::textItem(QStringLiteral("m1"), owner,
                                                                           QStringLiteral("Grüezi 😀 :yt:"), published), &e));
        QCOMPARE(e.type, QStringLiteral("youtube.chat_message"));
        QCOMPARE(e.origin, QStringLiteral("youtube"));
        QCOMPARE(e.originId, QStringLiteral("m1"));
        QCOMPARE(e.time, published);
        QCOMPARE(e.data, (QJsonObject{{"message_id", "m1"}, {"user_id", "UCkanal"}, {"user_name", "Kanal"},
                                      {"text", QStringLiteral("Grüezi 😀 :yt:")}, {"is_owner", true}, {"is_moderator", true},
                                      {"is_member", false}, {"is_verified", true}, {"super_chat", QJsonValue::Null}}));
        QVERIFY(EventBus::validate(e).isEmpty());

        QVERIFY(YouTubeLiveChat::eventFromItem(
            YouTubeTestServer::superChatItem(QStringLiteral("m2"), member, QStringLiteral("Merci!"), QStringLiteral("CHF 5.00"), published), &e));
        QCOMPARE(e.type, QStringLiteral("youtube.chat_message"));
        QCOMPARE(e.data.value("text").toString(), QStringLiteral("Merci!"));
        QCOMPARE(e.data.value("super_chat").toString(), QStringLiteral("CHF 5.00"));
        QCOMPARE(e.data.value("is_member").toBool(), true);
        QVERIFY(EventBus::validate(e).isEmpty());
        // Super Chat ohne Kommentar: leerer Text
        QVERIFY(YouTubeLiveChat::eventFromItem(
            YouTubeTestServer::superChatItem(QStringLiteral("m3"), member, {}, QStringLiteral("CHF 2.00"), published), &e));
        QCOMPARE(e.data.value("text").toString(), QString());

        QVERIFY(YouTubeLiveChat::eventFromItem(YouTubeTestServer::deletedItem(QStringLiteral("m4"), owner, QStringLiteral("m1"), published), &e));
        QCOMPARE(e.type, QStringLiteral("youtube.message_deleted"));
        QCOMPARE(e.originId, QStringLiteral("m4"));
        QCOMPARE(e.data, (QJsonObject{{"message_id", "m1"}}));
        QVERIFY(EventBus::validate(e).isEmpty());

        QVERIFY(YouTubeLiveChat::eventFromItem(
            YouTubeTestServer::bannedItem(QStringLiteral("m5"), owner, member, QStringLiteral("300"), published), &e));
        QCOMPARE(e.type, QStringLiteral("youtube.user_banned"));
        QCOMPARE(e.data, (QJsonObject{{"user_id", "UCanna"}, {"ban_type", "temporary"}, {"duration_s", 300}}));
        QVERIFY(EventBus::validate(e).isEmpty());
        QVERIFY(YouTubeLiveChat::eventFromItem(YouTubeTestServer::bannedItem(QStringLiteral("m6"), owner, member, {}, published), &e));
        QCOMPARE(e.data, (QJsonObject{{"user_id", "UCanna"}, {"ban_type", "permanent"}, {"duration_s", QJsonValue::Null}}));

        // Andere Arten gehen nicht auf den Fluss
        QVERIFY(!YouTubeLiveChat::eventFromItem(
            YouTubeTestServer::item(QStringLiteral("m7"), QStringLiteral("newSponsorEvent"), published, member), &e));
        QVERIFY(!YouTubeLiveChat::eventFromItem(YouTubeTestServer::endedItem(QStringLiteral("m8"), owner, published), &e));
        // Gelöscht ohne Kennung: nichts
        QVERIFY(!YouTubeLiveChat::eventFromItem(YouTubeTestServer::deletedItem(QStringLiteral("m9"), owner, {}, published), &e));
    }

    // Suche ohne Stream im Takt, dann Chat lesen: ältere Nachrichten der ersten Antwort weg, alle Arten
    // auf dem Fluss, pageToken, Abstand nach pollingIntervalMillis, keine doppelten, Kontingent gezählt,
    // nur GET, Stopp.
    void readChat()
    {
        QVERIFY(login());
        const QJsonObject anna = viewer("UCanna", "Anna");
        const QJsonObject ben = viewer("UCben", "Ben");
        m_server->chats.insert(QStringLiteral("chat-1"), {});
        addText("alt", anna, QStringLiteral("Text von früher"), QDateTime::currentDateTimeUtc().addSecs(-120));
        addText("neu", anna, QStringLiteral("Text von eben"), QDateTime::currentDateTimeUtc().addSecs(-10));

        m_chat->start();
        QTRY_COMPARE_WITH_TIMEOUT(m_chat->state(), YouTubeLiveChat::State::Searching, kWait);
        QTRY_VERIFY_WITH_TIMEOUT(m_server->count(QStringLiteral("/youtube/v3/liveBroadcasts")) >= 2, kWait);
        QCOMPARE(m_server->count(QStringLiteral("/youtube/v3/liveChat/messages")), 0);

        m_server->activeBroadcasts = {{QStringLiteral("sendung-1"), QStringLiteral("Teststream"), QStringLiteral("chat-1")}};
        QTRY_COMPARE_WITH_TIMEOUT(m_chat->state(), YouTubeLiveChat::State::Live, kWait);
        QCOMPARE(m_chat->liveChatId(), QStringLiteral("chat-1"));
        QCOMPARE(m_chat->broadcastTitle(), QStringLiteral("Teststream"));
        QTRY_VERIFY_WITH_TIMEOUT(eventWithId(QStringLiteral("neu")), kWait);
        QVERIFY(!eventWithId(QStringLiteral("alt")));

        addText("m3", ben, QStringLiteral("Hallo zusammen"));
        m_server->addMessage(QStringLiteral("chat-1"), YouTubeTestServer::superChatItem(QStringLiteral("m4"), anna,
                                                                                        QStringLiteral("Für dich"), QStringLiteral("CHF 5.00")));
        m_server->addMessage(QStringLiteral("chat-1"), YouTubeTestServer::deletedItem(QStringLiteral("m5"), anna, QStringLiteral("m3")));
        m_server->addMessage(QStringLiteral("chat-1"), YouTubeTestServer::bannedItem(QStringLiteral("m6"), anna, ben, QStringLiteral("300")));
        m_server->addMessage(QStringLiteral("chat-1"), YouTubeTestServer::bannedItem(QStringLiteral("m7"), anna, ben));
        m_server->addMessage(QStringLiteral("chat-1"),
                             YouTubeTestServer::item(QStringLiteral("m8"), QStringLiteral("newSponsorEvent"),
                                                     QDateTime::currentDateTimeUtc(), ben));
        m_texts << QStringLiteral("Für dich");
        QTRY_VERIFY_WITH_TIMEOUT(eventWithId(QStringLiteral("m7")), kWait);
        QCOMPARE(m_events.size(), 6);
        QCOMPARE(eventWithId(QStringLiteral("m3"))->data.value("text").toString(), QStringLiteral("Hallo zusammen"));
        QCOMPARE(eventWithId(QStringLiteral("m4"))->data.value("super_chat").toString(), QStringLiteral("CHF 5.00"));
        QCOMPARE(eventWithId(QStringLiteral("m5"))->type, QStringLiteral("youtube.message_deleted"));
        QCOMPARE(eventWithId(QStringLiteral("m5"))->data.value("message_id").toString(), QStringLiteral("m3"));
        QCOMPARE(eventWithId(QStringLiteral("m6"))->data.value("duration_s").toInt(), 300);
        QCOMPARE(eventWithId(QStringLiteral("m7"))->data.value("ban_type").toString(), QStringLiteral("permanent"));

        // Dieselbe Nachricht nochmals (Google liefert sie doppelt): nur einmal auf dem Fluss
        addText("m3", ben, QStringLiteral("Hallo zusammen"));
        addText("m9", ben, QStringLiteral("Noch etwas"));
        QTRY_VERIFY_WITH_TIMEOUT(eventWithId(QStringLiteral("m9")), kWait);
        QCOMPARE(countId(QStringLiteral("m3")), 1);
        QCOMPARE(m_bus->rejectedCount(), 0);

        // pageToken aus der letzten Antwort, Abstand mindestens pollingIntervalMillis
        const QList<testhelp::YouTubeHttpRequest> polls = m_server->requestsTo(QStringLiteral("/youtube/v3/liveChat/messages"));
        QVERIFY(polls.size() >= 3);
        QVERIFY(!polls.first().query.hasQueryItem(QStringLiteral("pageToken")));
        QCOMPARE(polls.at(1).queryValue(QStringLiteral("pageToken")), QStringLiteral("seite-2"));
        for (qsizetype i = 1; i < polls.size(); ++i) {
            const qint64 gap = polls.at(i).receivedMs - polls.at(i - 1).receivedMs;
            QVERIFY2(gap >= m_server->pollingIntervalMillis - 20, qPrintable(QStringLiteral("Abstand %1 ms").arg(gap)));
        }
        // Suche: ohne mine, mit broadcastType=all
        const testhelp::YouTubeHttpRequest search = m_server->requestsTo(QStringLiteral("/youtube/v3/liveBroadcasts")).first();
        QVERIFY(!search.query.hasQueryItem(QStringLiteral("mine")));
        QCOMPARE(search.queryValue(QStringLiteral("broadcastType")), QStringLiteral("all"));
        QCOMPARE(search.queryValue(QStringLiteral("part")), QStringLiteral("snippet"));

        // Nur GET an die Data API
        for (const testhelp::YouTubeHttpRequest &r : m_server->log) {
            if (r.path.startsWith(QLatin1String("/youtube/")))
                QCOMPARE(r.method, QByteArray("GET"));
        }

        m_chat->stop();
        QCOMPARE(m_chat->state(), YouTubeLiveChat::State::Off);
        QVERIFY(m_chat->liveChatId().isEmpty());
        // Kontingent: Anmeldung (channels.list 1), Suche je 1, Chat je 5
        const QDateTime now = QDateTime::currentDateTimeUtc();
        QCOMPARE(m_quota->used(now), m_server->count(QStringLiteral("/youtube/v3/channels"))
                                         + m_server->count(QStringLiteral("/youtube/v3/liveBroadcasts"))
                                         + 5 * m_server->count(QStringLiteral("/youtube/v3/liveChat/messages")));
        QCOMPARE(m_server->count(QStringLiteral("/youtube/v3/channels")), 1);
        const int before = apiCount();
        QTest::qWait(600);
        QCOMPARE(apiCount(), before);
    }

    // twitch.stream_online auf dem Fluss: sofort suchen, nicht erst nach dem Takt.
    void streamOnlineSearchesNow()
    {
        QVERIFY(login());
        m_chat = makeChat(chatTiming(60000));
        m_chat->start();
        QTRY_COMPARE_WITH_TIMEOUT(m_chat->state(), YouTubeLiveChat::State::Searching, kWait);
        QCOMPARE(m_server->count(QStringLiteral("/youtube/v3/liveBroadcasts")), 1);
        m_server->activeBroadcasts = {{QStringLiteral("sendung-1"), QStringLiteral("Teststream"), QStringLiteral("chat-1")}};
        m_server->chats.insert(QStringLiteral("chat-1"), {});
        Event online;
        online.type = QStringLiteral("twitch.stream_online");
        online.data = {{"started_at", "2026-12-02T10:00:00Z"}, {"kind", "live"}, {"at_start", false}};
        QVERIFY(m_bus->publish(online));
        QTRY_COMPARE_WITH_TIMEOUT(m_chat->state(), YouTubeLiveChat::State::Live, 3000);
        QCOMPARE(m_server->count(QStringLiteral("/youtube/v3/liveBroadcasts")), 2);
    }

    void chatEnds_data()
    {
        QTest::addColumn<QString>("how");
        QTest::newRow("offlineAt") << QStringLiteral("offline");
        QTest::newRow("chatEndedEvent") << QStringLiteral("event");
        QTest::newRow("liveChatEnded") << QStringLiteral("ended");
        QTest::newRow("liveChatNotFound") << QStringLiteral("notfound");
    }

    // Ende des Chats: zurück zur Suche.
    void chatEnds()
    {
        QFETCH(QString, how);
        QVERIFY(login());
        QVERIFY(goLive());
        m_server->activeBroadcasts.clear();
        if (how == QLatin1String("offline"))
            m_server->offlineChats.insert(QStringLiteral("chat-1"));
        else if (how == QLatin1String("event"))
            m_server->addMessage(QStringLiteral("chat-1"), YouTubeTestServer::endedItem(QStringLiteral("ende"), viewer("UCkanal", "Kanal")));
        else if (how == QLatin1String("ended"))
            m_server->endedChats.insert(QStringLiteral("chat-1"));
        else
            m_server->chats.remove(QStringLiteral("chat-1"));
        QTRY_COMPARE_WITH_TIMEOUT(m_chat->state(), YouTubeLiveChat::State::Searching, kWait);
        QVERIFY(m_chat->liveChatId().isEmpty());
        const int searches = m_server->count(QStringLiteral("/youtube/v3/liveBroadcasts"));
        QTRY_VERIFY_WITH_TIMEOUT(m_server->count(QStringLiteral("/youtube/v3/liveBroadcasts")) > searches, kWait);
        const int polls = m_server->count(QStringLiteral("/youtube/v3/liveChat/messages"));
        QTest::qWait(400);
        QCOMPARE(m_server->count(QStringLiteral("/youtube/v3/liveChat/messages")), polls);
    }

    // 401: einmal erneuern, dann weiterlesen.
    void renewAfter401()
    {
        QVERIFY(login());
        QVERIFY(goLive());
        m_server->invalidateAccess();
        addText("nach401", viewer("UCanna", "Anna"), QStringLiteral("Nach dem Erneuern"));
        QTRY_VERIFY_WITH_TIMEOUT(eventWithId(QStringLiteral("nach401")), kWait);
        QCOMPARE(m_server->count(QStringLiteral("/token"), QStringLiteral("refresh_token")), 1);
        QCOMPARE(m_chat->state(), YouTubeLiveChat::State::Live);
    }

    // 500 und Netzfehler: neuer Versuch, Zustand Error, danach wieder Live.
    void retryAfterServerError()
    {
        QVERIFY(login());
        QVERIFY(goLive());
        m_server->failApi = 2;
        QTRY_COMPARE_WITH_TIMEOUT(m_chat->state(), YouTubeLiveChat::State::Error, kWait);
        QVERIFY(m_chat->message().contains(QStringLiteral("Neuer Versuch")));
        addText("danach", viewer("UCanna", "Anna"), QStringLiteral("Wieder da"));
        QTRY_VERIFY_WITH_TIMEOUT(eventWithId(QStringLiteral("danach")), kWait);
        QCOMPARE(m_chat->state(), YouTubeLiveChat::State::Live);
    }

    // quotaExceeded von Google: anhalten bis zum Tageswechsel.
    void quotaExceededStops()
    {
        QVERIFY(login());
        QVERIFY(goLive());
        m_server->quotaExceeded = true;
        QTRY_COMPARE_WITH_TIMEOUT(m_chat->state(), YouTubeLiveChat::State::QuotaStop, kWait);
        QVERIFY(m_chat->message().contains(QStringLiteral("Kontingent")));
        QVERIFY(m_quota->stopped(QDateTime::currentDateTimeUtc()));
        const int before = apiCount();
        QTest::qWait(800);
        QCOMPARE(apiCount(), before);
    }

    // Eigene Zählung bei 95 %: die letzte erlaubte Abfrage, danach nichts mehr.
    void quotaStopAt95()
    {
        QVERIFY(login());
        m_quota->setDailyLimit(10000);
        const QDateTime now = QDateTime::currentDateTimeUtc();
        m_quota->restore(YouTubeQuota::pacificDay(now), 9494, false);
        QVERIFY(goLive()); // Suche 9495, Abfrage 9500
        QTRY_COMPARE_WITH_TIMEOUT(m_chat->state(), YouTubeLiveChat::State::QuotaStop, kWait);
        QCOMPARE(m_quota->used(QDateTime::currentDateTimeUtc()), 9500);
        QCOMPARE(m_server->count(QStringLiteral("/youtube/v3/liveChat/messages")), 1);
        QVERIFY(m_chat->message().contains(QStringLiteral("9500 von 10000")));
        const int before = apiCount();
        QTest::qWait(600);
        QCOMPARE(apiCount(), before);
    }

    // Ohne Anmeldung keine Anfrage; nach der Anmeldung sucht er selbst.
    void waitsForLogin()
    {
        m_chat->start();
        QCOMPARE(m_chat->state(), YouTubeLiveChat::State::NoLogin);
        QVERIFY(m_chat->message().contains(QStringLiteral("angemeldet")));
        QTest::qWait(300);
        QCOMPARE(apiCount(), 0);
        QVERIFY(login());
        QTRY_COMPARE_WITH_TIMEOUT(m_chat->state(), YouTubeLiveChat::State::Searching, kWait);
        QVERIFY(m_server->count(QStringLiteral("/youtube/v3/liveBroadcasts")) >= 1);
    }

    // Kein Token, Code, pageToken oder Text der Zuschauer im Protokoll (läuft zuletzt).
    void zzNoSecretsInLog()
    {
        QVERIFY(!m_secrets.isEmpty());
        for (const QString &message : std::as_const(g_messages)) {
            for (const QString &secret : std::as_const(m_secrets))
                QVERIFY2(secret.isEmpty() || !message.contains(secret), qPrintable(message));
            for (const QString &text : std::as_const(m_texts))
                QVERIFY2(!message.contains(text), qPrintable(message));
        }
        QVERIFY(g_messages.join(QLatin1Char('\n')).contains(QStringLiteral("YouTube: aktiver Stream gefunden")));
    }
};

QTEST_GUILESS_MAIN(TestYouTubeChat)
#include "tst_youtubechat.moc"
