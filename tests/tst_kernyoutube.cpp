// Tests der Anbindung an YouTube im Kern (P16 A12): dss-core als eigener Prozess gegen den Testserver
// tests/youtubetestserver.h (--youtube-testserver), ein Fenster als roher Socket, der «Browser» ein
// eigener QNetworkAccessManager (folgt der Umleitung auf 127.0.0.1 wie tst_youtubeanmeldung).
// - Client Secret über update_settings, Anmeldung über youtube_login_start, youtube_status mit
//   Adresse der Zustimmung, Konto, Live-Chat und Kontingent; connections.youtube; youtube.chat_message
//   bis zum Fenster;
// - Neustart behält die Anmeldung und den Verbrauch des Tages (youtube-kontingent.json), Abmelden
//   löscht die Datei;
// - kein Token, kein Code und kein Secret im Protokoll, kein Token im Socket;
// - YouTube aus: youtube_login_start abgewiesen; --youtube-testserver mit fremder Adresse: Exit-Code 1.
// Eigener Datenordner, eigener Ordner der Einstellungen; die Geheimnisse legt systemd-creds --user ab
// (wie tst_kerntwitch).

#include "prozesshilfe.h"
#include "protocol.h"
#include "version.h"
#include "youtubetestserver.h"

#include <QFile>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTemporaryDir>
#include <QTest>
#include <QUrlQuery>

using namespace dss;
using testhelp::YouTubeTestServer;

namespace {

constexpr int kWait = 15000;
const QString kClientId = QStringLiteral("testclient.apps.googleusercontent.com");

// Fenster als roher Socket: sammelt jedes Byte (Suche nach Token) und die Nachrichten.
class Window
{
public:
    bool open(const QString &socketPath)
    {
        m_socket.connectToServer(socketPath);
        if (!m_socket.waitForConnected(5000))
            return false;
        QObject::connect(&m_socket, &QLocalSocket::readyRead, [this] { read(); });
        Hello hello;
        hello.program = QStringLiteral("tst_kernyoutube");
        hello.version = version();
        hello.protocolVersion = kProtocolVersion;
        send(helloMessage(hello));
        return true;
    }
    void send(const QJsonObject &message)
    {
        m_socket.write(encodeMessage(message));
        m_socket.flush();
    }
    QJsonObject latest(const char *type) const
    {
        for (qsizetype i = m_messages.size() - 1; i >= 0; --i) {
            if (messageType(m_messages[i]) == QLatin1String(type))
                return m_messages[i];
        }
        return {};
    }
    std::optional<YouTubeStatusInfo> status() const
    {
        YouTubeStatusInfo info;
        QString error;
        const QJsonObject m = latest(msg::kYouTubeStatus);
        if (m.isEmpty() || !parseYouTubeStatus(m, &info, &error))
            return std::nullopt;
        return info;
    }
    bool waitForStatus(const std::function<bool(const YouTubeStatusInfo &)> &check)
    {
        return QTest::qWaitFor([&] {
            const std::optional<YouTubeStatusInfo> s = status();
            return s && check(*s);
        }, kWait);
    }
    std::optional<SettingsInfo> settings() const
    {
        SettingsInfo info;
        QString error;
        const QJsonObject m = latest(msg::kSettings);
        if (m.isEmpty() || !parseSettings(m, &info, &error))
            return std::nullopt;
        return info;
    }
    QString youtubeConnection() const { return latest(msg::kConnections).value(QStringLiteral("youtube")).toString(); }
    std::optional<ChangeResult> result(qint64 requestId) const
    {
        for (const QJsonObject &m : m_messages) {
            ChangeResult r;
            QString error;
            if (messageType(m) == QLatin1String(msg::kChangeResult) && parseChangeResult(m, &r, &error)
                && r.requestId == requestId)
                return r;
        }
        return std::nullopt;
    }
    std::optional<ChangeResult> waitForResult(qint64 requestId)
    {
        if (!QTest::qWaitFor([&] { return result(requestId).has_value(); }, kWait))
            return std::nullopt;
        return result(requestId);
    }
    QStringList eventTypes() const
    {
        QStringList types;
        for (const QJsonObject &m : m_messages) {
            if (messageType(m) == QLatin1String(msg::kEvent))
                types << m.value(QStringLiteral("event")).toObject().value(QStringLiteral("type")).toString();
        }
        return types;
    }
    QByteArray received() const { return m_received; }

private:
    void read()
    {
        const QByteArray data = m_socket.readAll();
        m_received += data;
        m_lines.append(data);
        QByteArray line;
        while (m_lines.next(&line) == LineSplitter::Result::Line) {
            QJsonObject message;
            QString error;
            if (decodeMessage(line, &message, &error))
                m_messages.append(message);
        }
    }

    QLocalSocket m_socket;
    LineSplitter m_lines;
    QList<QJsonObject> m_messages;
    QByteArray m_received;
};

class Core
{
public:
    Core(const QString &dataDir, const QString &socketPath, const QString &configHome, const QStringList &args)
    {
        testhelp::writeEmptyActions(dataDir);
        m_process = testhelp::startCore(dataDir, socketPath, configHome, args);
        QObject::connect(m_process.get(), &QProcess::readyReadStandardError,
                         [this] { m_log += QString::fromUtf8(m_process->readAllStandardError()); });
    }
    bool waitForLog(const QString &text, int timeoutMs = kWait)
    {
        return QTest::qWaitFor([&] { return m_log.contains(text); }, timeoutMs);
    }
    bool stop()
    {
        m_process->terminate();
        const bool ok = m_process->waitForFinished(10000) && m_process->exitStatus() == QProcess::NormalExit
                        && m_process->exitCode() == 0;
        m_log += QString::fromUtf8(m_process->readAllStandardError());
        m_log += QString::fromUtf8(m_process->readAllStandardOutput());
        return ok;
    }
    QString log() const { return m_log; }

private:
    std::unique_ptr<QProcess> m_process;
    QString m_log;
};

// update_settings mit request_id; set ändert die Felder
QJsonObject settingsUpdate(qint64 requestId, const std::function<void(SettingsUpdate &)> &set)
{
    SettingsUpdate update;
    update.requestId = requestId;
    set(update);
    return settingsUpdateMessage(update);
}

// Ordner der Einstellungen mit kern.ini; [youtube] eingeschaltet oder nicht
QString youtubeConfigHome(bool enabled)
{
    const QString home = testhelp::testConfigHome();
    QFile ini(home + QStringLiteral("/dons-streaming-studio-entwicklung/kern.ini"));
    if (enabled && ini.open(QIODevice::Append))
        ini.write("[youtube]\naktiv=ja\nclient-id=" + kClientId.toUtf8() + "\nkontingent=20000\n");
    return home;
}

} // namespace

class TestCoreYouTube : public QObject
{
    Q_OBJECT

    QNetworkAccessManager m_browser;

    // Wie der Browser: Adresse öffnen und der Umleitung auf 127.0.0.1 folgen; HTTP-Status.
    int browse(const QUrl &url)
    {
        QNetworkRequest request(url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        QNetworkReply *reply = m_browser.get(request);
        if (!QTest::qWaitFor([reply] { return reply->isFinished(); }, kWait))
            reply->abort();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        return status;
    }

private slots:
    // Secret, Anmeldung, Live-Chat bis zum Fenster, Neustart mit Anmeldung und Verbrauch, Abmelden.
    void loginChatRestartLogout()
    {
        YouTubeTestServer server;
        server.clientId = kClientId;
        server.clientSecret = QStringLiteral("geheim-") + QUuid::createUuid().toString(QUuid::Id128).left(16);
        server.activeBroadcasts.append({QStringLiteral("sendung1"), QStringLiteral("Test-Stream"), QStringLiteral("chat1")});
        server.addMessage(QStringLiteral("chat1"),
                          YouTubeTestServer::textItem(QStringLiteral("m1"),
                                                      YouTubeTestServer::author(QStringLiteral("UCzuschauer"),
                                                                                QStringLiteral("Zuschauer")),
                                                      QStringLiteral("Hallo vom Test")));
        QVERIFY(server.start());
        const QStringList args{QStringLiteral("--youtube-testserver"), server.baseUrl().toString()};

        QTemporaryDir data;
        const auto runtime = testhelp::runtimeDir();
        QVERIFY(data.isValid() && runtime->isValid());
        const QString socketPath = runtime->filePath(QStringLiteral("kern.sock"));
        const QString configHome = youtubeConfigHome(true);
        const QString settingsDir = configHome + QStringLiteral("/dons-streaming-studio-entwicklung");
        const QString tokenFile = settingsDir + QStringLiteral("/youtube-token.cred");
        const QString secretFile = settingsDir + QStringLiteral("/youtube-client-secret.cred");
        const QString quotaFile = data.filePath(QStringLiteral("youtube-kontingent.json"));
        QString log;
        QByteArray received;
        QString authorizationUrl;
        int usedBefore = 0;

        {
            Core core(data.path(), socketPath, configHome, args);
            QVERIFY2(core.waitForLog(QStringLiteral("YouTube: eingeschaltet")), qPrintable(core.log()));
            Window window;
            QVERIFY(window.open(socketPath));
            QVERIFY(window.waitForStatus([](const YouTubeStatusInfo &s) {
                return s.enabled && s.accountState == QLatin1String("off") && s.chatState == QLatin1String("no_login");
            }));
            QCOMPARE(window.status()->quotaLimit, 20000);
            QCOMPARE(window.status()->quotaStopAt, 19000);
            QVERIFY(window.status()->quotaResetAt.isValid());
            QCOMPARE(window.youtubeConnection(), QStringLiteral("off"));

            // Client Secret: nur «gesetzt» kommt zurück, Datei verschlüsselt
            window.send(settingsUpdate(1, [&](SettingsUpdate &u) { u.youtubeClientSecret = server.clientSecret; }));
            std::optional<ChangeResult> r = window.waitForResult(1);
            QVERIFY(r && r->ok);
            QVERIFY(QTest::qWaitFor([&] { return window.settings() && window.settings()->youtubeClientSecretSet; }, kWait));
            QVERIFY(QFile::exists(secretFile));

            // Anmeldung: Adresse der Zustimmung im Status, der Test ist der Browser
            window.send(youtubeRequestMessage(msg::kYouTubeLoginStart, 2));
            r = window.waitForResult(2);
            QVERIFY(r && r->ok);
            QVERIFY(window.waitForStatus([](const YouTubeStatusInfo &s) { return s.loginPending.has_value(); }));
            authorizationUrl = window.status()->loginPending->authorizationUrl;
            QVERIFY2(authorizationUrl.startsWith(server.baseUrl().toString() + QStringLiteral("/o/oauth2/v2/auth?")),
                     qPrintable(authorizationUrl));
            QCOMPARE(browse(QUrl(authorizationUrl)), 200);
            QVERIFY2(window.waitForStatus([](const YouTubeStatusInfo &s) {
                         return s.accountState == QLatin1String("ok") && !s.loginPending;
                     }),
                     qPrintable(core.log()));
            QCOMPARE(window.status()->channelTitle, QStringLiteral("Testkanal"));
            QCOMPARE(window.status()->channelId, server.account.channelId);
            QVERIFY(QFile::exists(tokenFile));
            // Secret ging beim Tausch mit
            QCOMPARE(server.authorizations.size(), 1);

            // Live-Chat: Sendung gefunden, Nachricht als Ereignis beim Fenster
            window.send(subscribeEventsMessage({{QStringLiteral("youtube.")}, false}));
            QVERIFY2(window.waitForStatus([](const YouTubeStatusInfo &s) { return s.chatState == QLatin1String("live"); }),
                     qPrintable(core.log()));
            QCOMPARE(window.status()->broadcastTitle, QStringLiteral("Test-Stream"));
            QVERIFY(QTest::qWaitFor([&] { return window.youtubeConnection() == QLatin1String("connected"); }, kWait));
            server.addMessage(QStringLiteral("chat1"),
                              YouTubeTestServer::textItem(QStringLiteral("m2"),
                                                          YouTubeTestServer::author(QStringLiteral("UCzuschauer"),
                                                                                    QStringLiteral("Zuschauer")),
                                                          QStringLiteral("Zweite Nachricht")));
            QVERIFY2(QTest::qWaitFor([&] { return window.eventTypes().contains(QStringLiteral("youtube.chat_message")); },
                                     kWait),
                     qPrintable(window.eventTypes().join(QLatin1Char(','))));
            // Verbrauch: channels.list (1) + liveBroadcasts.list (1) + mindestens eine Abfrage (5)
            QVERIFY(window.waitForStatus([](const YouTubeStatusInfo &s) { return s.quotaUsed >= 7; }));
            QVERIFY(!window.status()->quotaStopped);

            QVERIFY(core.stop());
            usedBefore = window.status()->quotaUsed;
            log += core.log();
            received += window.received();
        }

        // Verbrauch des Tages liegt im Datenordner
        QFile file(quotaFile);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QJsonObject saved = QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        QVERIFY2(saved.value(QStringLiteral("used")).toInt() >= usedBefore, qPrintable(QString::number(usedBefore)));
        QVERIFY(saved.value(QStringLiteral("day")).toString().size() == 10);

        // Neustart: angemeldet ohne Browser, Verbrauch zählt weiter
        server.activeBroadcasts.clear();
        {
            Core core(data.path(), socketPath, configHome, args);
            Window window;
            QVERIFY2(core.waitForLog(QStringLiteral("YouTube: eingeschaltet")), qPrintable(core.log()));
            QVERIFY(window.open(socketPath));
            QVERIFY2(window.waitForStatus([](const YouTubeStatusInfo &s) {
                         return s.accountState == QLatin1String("ok") && s.chatState == QLatin1String("searching");
                     }),
                     qPrintable(core.log()));
            QVERIFY(window.status()->quotaUsed >= saved.value(QStringLiteral("used")).toInt());
            QVERIFY(QTest::qWaitFor([&] { return window.youtubeConnection() == QLatin1String("connected"); }, kWait));

            // Abmelden löscht die Datei
            window.send(youtubeRequestMessage(msg::kYouTubeLogout, 3));
            const std::optional<ChangeResult> r = window.waitForResult(3);
            QVERIFY(r && r->ok);
            QVERIFY(window.waitForStatus([](const YouTubeStatusInfo &s) {
                return s.accountState == QLatin1String("off") && s.channelTitle.isEmpty();
            }));
            QVERIFY(QTest::qWaitFor([&] { return !QFile::exists(tokenFile); }, kWait));
            QVERIFY(QTest::qWaitFor([&] { return window.youtubeConnection() == QLatin1String("off"); }, kWait));

            // Secret löschen
            window.send(settingsUpdate(4, [](SettingsUpdate &u) { u.youtubeClientSecret = QString(); }));
            const std::optional<ChangeResult> deleted = window.waitForResult(4);
            QVERIFY(deleted && deleted->ok);
            QVERIFY(!QFile::exists(secretFile));

            QVERIFY(core.stop());
            log += core.log();
            received += window.received();
        }

        // Keine Geheimnisse im Protokoll. Im Socket kein Token, kein Code, kein code_verifier und kein
        // Secret; state steht nur in der Adresse der Zustimmung (youtube_status während der Anmeldung).
        const QString state = QUrlQuery(QUrl(authorizationUrl)).queryItemValue(QStringLiteral("state"));
        QVERIFY(!state.isEmpty());
        QStringList secrets = server.secrets();
        secrets.append(server.clientSecret);
        for (const QString &secret : std::as_const(secrets)) {
            QVERIFY2(!log.contains(secret), qPrintable(QStringLiteral("im Protokoll: ") + secret.left(12)));
            if (secret != state)
                QVERIFY2(!received.contains(secret.toUtf8()), qPrintable(QStringLiteral("im Socket: ") + secret.left(12)));
        }
        QCOMPARE(received.count(state.toUtf8()), received.count(authorizationUrl.toUtf8()));
        QVERIFY(!log.contains(QStringLiteral("Hallo vom Test")));
    }

    // YouTube aus (kern.ini ohne [youtube]): youtube_status ohne Anmeldung, Anfragen abgewiesen,
    // Einschalten ohne Client-ID abgewiesen.
    void disabled()
    {
        QTemporaryDir data;
        const auto runtime = testhelp::runtimeDir();
        QVERIFY(data.isValid() && runtime->isValid());
        const QString socketPath = runtime->filePath(QStringLiteral("kern.sock"));
        Core core(data.path(), socketPath, youtubeConfigHome(false), {});
        Window window;
        QVERIFY(QTest::qWaitFor([&] { return window.open(socketPath); }, kWait));
        QVERIFY(window.waitForStatus([](const YouTubeStatusInfo &s) {
            return s.enabled && s.accountState == QLatin1String("off") && s.chatState == QLatin1String("off");
        }));
        QCOMPARE(window.status()->quotaLimit, 10000);
        window.send(youtubeRequestMessage(msg::kYouTubeLoginStart, 1));
        std::optional<ChangeResult> r = window.waitForResult(1);
        QVERIFY(r && !r->ok);
        QVERIFY2(r->message.contains(QStringLiteral("YouTube ist aus")), qPrintable(r->message));
        window.send(settingsUpdate(2, [](SettingsUpdate &u) { u.youtubeEnabled = true; }));
        r = window.waitForResult(2);
        QVERIFY(r && !r->ok);
        QVERIFY2(r->message.contains(QStringLiteral("braucht die Client-ID")), qPrintable(r->message));
        window.send(settingsUpdate(3, [](SettingsUpdate &u) { u.youtubeQuota = 50; }));
        r = window.waitForResult(3);
        QVERIFY(r && !r->ok);
        QVERIFY2(r->message.contains(QStringLiteral("Tageskontingent 50 ungültig")), qPrintable(r->message));
        window.send(settingsUpdate(4, [](SettingsUpdate &u) { u.youtubeQuota = 500; }));
        r = window.waitForResult(4);
        QVERIFY(r && r->ok);
        QVERIFY(window.waitForStatus([](const YouTubeStatusInfo &s) { return s.quotaLimit == 500 && s.quotaStopAt == 475; }));
        QCOMPARE(window.youtubeConnection(), QStringLiteral("off"));
        QVERIFY(core.stop());
    }

    // --youtube-testserver nur mit http://127.0.0.1:PORT
    void testServerAddress()
    {
        QTemporaryDir data;
        const auto runtime = testhelp::runtimeDir();
        QVERIFY(data.isValid() && runtime->isValid());
        Core core(data.path(), runtime->filePath(QStringLiteral("kern.sock")), testhelp::testConfigHome(),
                  {QStringLiteral("--youtube-testserver"), QStringLiteral("https://www.googleapis.com")});
        QVERIFY(core.waitForLog(QStringLiteral("--youtube-testserver")));
        QVERIFY(!core.stop() || core.log().contains(QStringLiteral("Kern startet nicht")));
        QVERIFY2(core.log().contains(QStringLiteral("erlaubt ist nur http://127.0.0.1:PORT")), qPrintable(core.log()));
    }
};

QTEST_GUILESS_MAIN(TestCoreYouTube)
#include "tst_kernyoutube.moc"
