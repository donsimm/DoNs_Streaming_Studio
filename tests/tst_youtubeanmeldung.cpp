// Anmeldung bei Google für YouTube (P16 A10) gegen den Testserver tests/youtubetestserver.h auf
// 127.0.0.1: Loopback mit PKCE (Adresse der Zustimmung, Umleitung auf 127.0.0.1, Tausch mit
// code_verifier, Kanal), abgelehnte Zustimmung, fremder state, Zeit abgelaufen, Abbrechen, Konto ohne
// Kanal, abgewiesener Tausch, Client Secret; Erneuern vor Ablauf, nach 401 (renew), abgewiesen,
// Netzfehler; Laden beim Start, unlesbare Datei, Abmelden. Kein Token, Code, code_verifier, state oder
// Secret im Protokoll.
//
// Ablage: SecretStore mit einem Ersatz für systemd-creds (base64) wie tst_twitchanmeldung; systemd-creds
// selbst prüft tst_obspasswort. Der «Browser» ist ein eigener QNetworkAccessManager, der der Umleitung
// des Testservers auf 127.0.0.1 folgt.

#include "secretstore.h"
#include "youtubeauth.h"
#include "youtubetestserver.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using dss::SecretStore;
using dss::youtube::Endpoints;
using dss::youtube::YouTubeAuth;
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

YouTubeAuth::Timing fastTiming()
{
    YouTubeAuth::Timing timing;
    timing.retryMin = 50;
    timing.retryMax = 400;
    timing.requestTimeout = 5000;
    timing.loginTimeout = 20000;
    return timing;
}

// Ersatz für systemd-creds: base64 statt Verschlüsselung, Befehlszeile wie SecretStore.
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

QJsonObject storedToken(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(QByteArray::fromBase64(f.readAll())).object();
}

struct Account
{
    Account(const QString &file, const QString &program, QNetworkAccessManager *network, YouTubeTestServer *server,
            const YouTubeAuth::Timing &timing)
        : path(file)
        , store(file, QStringLiteral("dss-youtube-test"), {QStringLiteral("YouTube-Token"), QStringLiteral("Anmeldung")},
                program)
        , auth(network, &store, timing)
    {
        auth.setEndpoints(Endpoints::testServer(server->baseUrl()));
        auth.setClientId(server->clientId);
    }
    QString path;
    SecretStore store;
    YouTubeAuth auth;
};

struct Page
{
    int status = 0;
    QString text;
};

} // namespace

class TestYouTubeLogin : public QObject
{
    Q_OBJECT

    QNetworkAccessManager m_network;
    QNetworkAccessManager m_browser;
    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<YouTubeTestServer> m_server;
    QString m_program;
    QStringList m_secrets; // alle ausgegebenen Geheimnisse, für die Suche im Protokoll

    std::unique_ptr<Account> account(const YouTubeAuth::Timing &timing = fastTiming())
    {
        return std::make_unique<Account>(m_dir->filePath(QStringLiteral("youtube-token.cred")), m_program, &m_network,
                                         m_server.get(), timing);
    }

    // Wie der Browser: Adresse öffnen und der Umleitung auf 127.0.0.1 folgen.
    Page browse(const QUrl &url)
    {
        QNetworkRequest request(url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        QNetworkReply *reply = m_browser.get(request);
        if (!QTest::qWaitFor([reply] { return reply->isFinished(); }, kWait))
            reply->abort();
        Page page{reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), QString::fromUtf8(reply->readAll())};
        reply->deleteLater();
        return page;
    }

    static QUrl redirectUri(const YouTubeAuth &auth)
    {
        return QUrl(QUrlQuery(auth.pending()->authorizationUrl).queryItemValue(QStringLiteral("redirect_uri"),
                                                                              QUrl::FullyDecoded));
    }

    static bool listening(const QUrl &uri)
    {
        QTcpSocket socket;
        socket.connectToHost(QHostAddress::LocalHost, quint16(uri.port()));
        return socket.waitForConnected(1000);
    }

    bool login(Account &a)
    {
        a.auth.startLogin();
        if (!a.auth.pending())
            return false;
        if (browse(a.auth.pending()->authorizationUrl).status != 200)
            return false;
        return QTest::qWaitFor([&a] { return a.auth.state() == YouTubeAuth::State::Ok; }, kWait);
    }

private slots:
    void initTestCase() { g_previousHandler = qInstallMessageHandler(captureMessage); }

    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_dir->isValid());
        m_program = fakeCreds(m_dir->path());
        m_server = std::make_unique<YouTubeTestServer>();
        QVERIFY(m_server->start());
    }

    void cleanup()
    {
        m_secrets << m_server->secrets();
        m_server.reset();
        m_dir.reset();
    }

    // Zum Schluss: kein Token, Code, code_verifier, state oder Secret in irgendeiner Meldung.
    void cleanupTestCase()
    {
        qInstallMessageHandler(g_previousHandler);
        QVERIFY(m_secrets.size() > 20);
        for (const QString &secret : std::as_const(m_secrets)) {
            for (const QString &message : std::as_const(g_messages))
                QVERIFY2(!message.contains(secret), qPrintable(QStringLiteral("Geheimnis im Protokoll: ") + message.left(40)));
        }
    }

    void loopbackWithPkce()
    {
        auto a = account();
        QCOMPARE(a->auth.state(), YouTubeAuth::State::Off);
        a->auth.startLogin();
        QVERIFY(a->auth.pending().has_value());
        QVERIFY(a->auth.pending()->expiresAt > QDateTime::currentDateTimeUtc().addSecs(15));

        // Adresse der Zustimmung: alle Angaben für Loopback mit PKCE
        const QUrl url = a->auth.pending()->authorizationUrl;
        QCOMPARE(url.path(), QStringLiteral("/o/oauth2/v2/auth"));
        const QUrlQuery query(url);
        const auto value = [&query](const char *name) { return query.queryItemValue(QLatin1String(name), QUrl::FullyDecoded); };
        QCOMPARE(value("client_id"), m_server->clientId);
        QCOMPARE(value("response_type"), QStringLiteral("code"));
        QCOMPARE(value("scope"), QStringLiteral("https://www.googleapis.com/auth/youtube.readonly"));
        QCOMPARE(value("code_challenge_method"), QStringLiteral("S256"));
        QCOMPARE(value("code_challenge").size(), 43); // BASE64URL von 32 Byte ohne «=»
        QVERIFY(value("state").size() >= 32);
        QCOMPARE(value("access_type"), QStringLiteral("offline"));
        const QUrl redirect = redirectUri(a->auth);
        QCOMPARE(redirect.scheme(), QStringLiteral("http"));
        QCOMPARE(redirect.host(), QStringLiteral("127.0.0.1"));
        QVERIFY(redirect.port() > 0);
        QVERIFY(listening(redirect));

        // Zwei Anmeldungen haben verschiedene Zufallswerte
        auto b = account();
        b->auth.startLogin();
        const QUrlQuery other(b->auth.pending()->authorizationUrl);
        QVERIFY(other.queryItemValue(QStringLiteral("state")) != value("state"));
        QVERIFY(other.queryItemValue(QStringLiteral("code_challenge")) != value("code_challenge"));
        QVERIFY(redirectUri(b->auth).port() != redirect.port());
        b->auth.cancelLogin();

        const Page page = browse(url);
        QCOMPARE(page.status, 200);
        QVERIFY(page.text.contains(QStringLiteral("abgeschlossen")));
        QTRY_COMPARE_WITH_TIMEOUT(a->auth.state(), YouTubeAuth::State::Ok, kWait);
        QVERIFY(a->auth.message().isEmpty());
        QVERIFY(!a->auth.pending().has_value());
        QCOMPARE(a->auth.channelId(), QStringLiteral("UCtestkanal000000000001"));
        QCOMPARE(a->auth.channelTitle(), QStringLiteral("Testkanal"));
        QCOMPARE(a->auth.scopes(), QStringList{dss::youtube::readonlyScope()});
        QCOMPARE(a->auth.accessToken(), m_server->latestToken()->access);
        QVERIFY(a->auth.expiresAt() > QDateTime::currentDateTimeUtc().addSecs(3500));

        // Tausch mit passendem code_verifier und derselben redirect_uri; danach lauscht niemand mehr
        QCOMPARE(m_server->pkceChecked, 1);
        const auto exchange = m_server->requestsTo(QStringLiteral("/token"));
        QCOMPARE(exchange.size(), 1);
        QCOMPARE(exchange.first().formValue(QStringLiteral("grant_type")), QStringLiteral("authorization_code"));
        QCOMPARE(QUrl(exchange.first().formValue(QStringLiteral("redirect_uri"))), redirect);
        const QString verifier = exchange.first().formValue(QStringLiteral("code_verifier"));
        QVERIFY(verifier.size() >= 43 && verifier.size() <= 128);
        QVERIFY(exchange.first().formValue(QStringLiteral("client_secret")).isEmpty());
        QVERIFY(!listening(redirect));

        // Abgelegt mit Kanal; Ersatz für systemd-creds mit dem Namen des Kontos
        QTRY_VERIFY_WITH_TIMEOUT(!storedToken(a->path).isEmpty(), kWait);
        const QJsonObject stored = storedToken(a->path);
        QCOMPARE(stored.value(QStringLiteral("access_token")).toString(), m_server->latestToken()->access);
        QCOMPARE(stored.value(QStringLiteral("refresh_token")).toString(), m_server->latestToken()->refresh);
        QCOMPARE(stored.value(QStringLiteral("channel_id")).toString(), QStringLiteral("UCtestkanal000000000001"));
        QCOMPARE(stored.value(QStringLiteral("channel_title")).toString(), QStringLiteral("Testkanal"));
        QVERIFY(QDateTime::fromString(stored.value(QStringLiteral("expires_at")).toString(), Qt::ISODateWithMs).isValid());
        QCOMPARE(QFile::permissions(a->path) & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());
    }

    void consentDenied()
    {
        auto a = account();
        m_server->decision = YouTubeTestServer::Decision::Deny;
        a->auth.startLogin();
        const QUrl redirect = redirectUri(a->auth);
        const Page page = browse(a->auth.pending()->authorizationUrl);
        QCOMPARE(page.status, 200);
        QVERIFY(page.text.contains(QStringLiteral("abgelehnt")));
        QTRY_COMPARE_WITH_TIMEOUT(a->auth.state(), YouTubeAuth::State::Error, kWait);
        QCOMPARE(a->auth.message(), QStringLiteral("Anmeldung bei YouTube abgelehnt (access_denied)."));
        QVERIFY(!a->auth.pending().has_value());
        QCOMPARE(m_server->count(QStringLiteral("/token")), 0);
        QVERIFY(!listening(redirect));
        QVERIFY(!QFile::exists(a->path));
    }

    // Eine Anfrage mit fremdem state (oder anderer Pfad) ändert nichts; die richtige Antwort gilt danach.
    void foreignStateIgnored()
    {
        auto a = account();
        a->auth.startLogin();
        const QUrl redirect = redirectUri(a->auth);
        QUrl foreign = redirect;
        foreign.setPath(QStringLiteral("/"));
        foreign.setQuery(QStringLiteral("code=fremd&state=falsch"));
        QCOMPARE(browse(foreign).status, 400);
        QUrl favicon = redirect;
        favicon.setPath(QStringLiteral("/favicon.ico"));
        QCOMPARE(browse(favicon).status, 404);
        QCOMPARE(a->auth.state(), YouTubeAuth::State::Off);
        QVERIFY(a->auth.pending().has_value());
        QCOMPARE(m_server->count(QStringLiteral("/token")), 0);

        QCOMPARE(browse(a->auth.pending()->authorizationUrl).status, 200);
        QTRY_COMPARE_WITH_TIMEOUT(a->auth.state(), YouTubeAuth::State::Ok, kWait);
    }

    void loginTimesOut()
    {
        YouTubeAuth::Timing timing = fastTiming();
        timing.loginTimeout = 300;
        auto a = account(timing);
        a->auth.startLogin();
        const QUrl redirect = redirectUri(a->auth);
        QTRY_VERIFY_WITH_TIMEOUT(!a->auth.pending().has_value(), kWait);
        QCOMPARE(a->auth.state(), YouTubeAuth::State::Off);
        QVERIFY(a->auth.message().contains(QStringLiteral("Zeit abgelaufen")));
        QVERIFY(!listening(redirect));
    }

    void cancel()
    {
        auto a = account();
        a->auth.startLogin();
        const QUrl url = a->auth.pending()->authorizationUrl;
        const QUrl redirect = redirectUri(a->auth);
        a->auth.cancelLogin();
        QVERIFY(!a->auth.pending().has_value());
        QVERIFY(!listening(redirect));
        QVERIFY(browse(url).status != 200); // Umleitung ins Leere
        QTest::qWait(200);
        QCOMPARE(a->auth.state(), YouTubeAuth::State::Off);
        QCOMPARE(m_server->count(QStringLiteral("/token")), 0);
    }

    void missingClientId()
    {
        auto a = account();
        a->auth.setClientId(QString());
        a->auth.startLogin();
        QVERIFY(!a->auth.pending().has_value());
        QCOMPARE(a->auth.state(), YouTubeAuth::State::Error);
        QVERIFY(a->auth.message().contains(QStringLiteral("Client-ID")));
    }

    // Konto ohne YouTube-Kanal: abgewiesen, Freigabe zurückgegeben, nichts abgelegt.
    void accountWithoutChannel()
    {
        auto a = account();
        m_server->account = {};
        a->auth.startLogin();
        QCOMPARE(browse(a->auth.pending()->authorizationUrl).status, 200);
        QTRY_COMPARE_WITH_TIMEOUT(a->auth.state(), YouTubeAuth::State::Error, kWait);
        QVERIFY(a->auth.message().contains(QStringLiteral("keinen YouTube-Kanal")));
        QTRY_VERIFY_WITH_TIMEOUT(m_server->latestToken()->revoked, kWait);
        QVERIFY(m_server->requestsTo(QStringLiteral("/revoke")).first().formValue(QStringLiteral("token"))
                == m_server->latestToken()->refresh);
        QVERIFY(!QFile::exists(a->path));
        QVERIFY(a->auth.accessToken().isEmpty());
    }

    void exchangeRejected()
    {
        auto a = account();
        m_server->rejectCode = true;
        a->auth.startLogin();
        QCOMPARE(browse(a->auth.pending()->authorizationUrl).status, 200);
        QTRY_COMPARE_WITH_TIMEOUT(a->auth.state(), YouTubeAuth::State::Error, kWait);
        QCOMPARE(a->auth.message(), QStringLiteral("Anmeldung bei YouTube nicht abgeschlossen (400, invalid_grant)."));
        QVERIFY(!QFile::exists(a->path));
    }

    // Ohne Refresh-Token taugt die Anmeldung nicht für den Dienst: abgewiesen.
    void noRefreshToken()
    {
        auto a = account();
        m_server->sendRefreshToken = false;
        a->auth.startLogin();
        QCOMPARE(browse(a->auth.pending()->authorizationUrl).status, 200);
        QTRY_COMPARE_WITH_TIMEOUT(a->auth.state(), YouTubeAuth::State::Error, kWait);
        QVERIFY(a->auth.message().contains(QStringLiteral("kein Refresh-Token")));
        QTRY_VERIFY_WITH_TIMEOUT(m_server->latestToken()->revoked, kWait);
        QVERIFY(!QFile::exists(a->path));
    }

    void clientSecret()
    {
        m_server->clientSecret = QStringLiteral("GOCSPX-testgeheimnis-123");
        auto a = account();
        a->auth.setClientSecret(QStringLiteral("falsch"));
        a->auth.startLogin();
        QCOMPARE(browse(a->auth.pending()->authorizationUrl).status, 200);
        QTRY_COMPARE_WITH_TIMEOUT(a->auth.state(), YouTubeAuth::State::Error, kWait);
        QCOMPARE(a->auth.message(), QStringLiteral("Anmeldung bei YouTube nicht abgeschlossen (401, invalid_client)."));

        a->auth.setClientSecret(m_server->clientSecret);
        QVERIFY(login(*a));
        QCOMPARE(m_server->requestsTo(QStringLiteral("/token")).last().formValue(QStringLiteral("client_secret")),
                 m_server->clientSecret);
        // Erneuern mit Secret
        bool renewed = false;
        a->auth.renew([&renewed](bool ok) { renewed = ok; });
        QTRY_VERIFY_WITH_TIMEOUT(renewed, kWait);
        QCOMPARE(m_server->requestsTo(QStringLiteral("/token")).last().formValue(QStringLiteral("client_secret")),
                 m_server->clientSecret);
    }

    // Erneuern 10 min vor Ablauf (gekürzt): neues Access-Token, Refresh-Token bleibt, Datei nachgeführt.
    void refreshBeforeExpiry()
    {
        m_server->accessExpiresIn = 3;
        YouTubeAuth::Timing timing = fastTiming();
        timing.refreshMargin = 2500;
        auto a = account(timing);
        QVERIFY(login(*a));
        m_server->accessExpiresIn = 3599; // nach dem ersten Erneuern Ruhe
        const QString firstAccess = a->auth.accessToken();
        const QString refresh = m_server->latestToken()->refresh;
        QTRY_VERIFY_WITH_TIMEOUT(m_server->count(QStringLiteral("/token"), QStringLiteral("refresh_token")) >= 1, kWait);
        QTRY_VERIFY_WITH_TIMEOUT(a->auth.accessToken() != firstAccess, kWait);
        QCOMPARE(a->auth.state(), YouTubeAuth::State::Ok);
        QCOMPARE(m_server->requestsTo(QStringLiteral("/token")).last().formValue(QStringLiteral("refresh_token")), refresh);
        QTRY_COMPARE_WITH_TIMEOUT(storedToken(a->path).value(QStringLiteral("access_token")).toString(),
                                  a->auth.accessToken(), kWait);
        QCOMPARE(storedToken(a->path).value(QStringLiteral("refresh_token")).toString(), refresh);
        QCOMPARE(storedToken(a->path).value(QStringLiteral("channel_id")).toString(), QStringLiteral("UCtestkanal000000000001"));
    }

    // Nach einem 401 der Data API: renew holt ein neues Token; mit neuem Refresh-Token wird es abgelegt.
    void renewAfter401()
    {
        auto a = account();
        QVERIFY(login(*a));
        m_server->rotateRefresh = true;
        m_server->invalidateAccess();
        const QString oldAccess = a->auth.accessToken();
        int calls = 0;
        bool result = false;
        a->auth.renew([&](bool ok) { ++calls; result = ok; });
        a->auth.renew([&](bool ok) { ++calls; result = result && ok; }); // läuft mit, nur ein Aufruf
        QTRY_COMPARE_WITH_TIMEOUT(calls, 2, kWait);
        QVERIFY(result);
        QCOMPARE(m_server->count(QStringLiteral("/token"), QStringLiteral("refresh_token")), 1);
        QVERIFY(a->auth.accessToken() != oldAccess);
        QCOMPARE(a->auth.accessToken(), m_server->latestToken()->access);
        QTRY_COMPARE_WITH_TIMEOUT(storedToken(a->path).value(QStringLiteral("refresh_token")).toString(),
                                  m_server->latestToken()->refresh, kWait);
    }

    void refreshRejected()
    {
        auto a = account();
        QVERIFY(login(*a));
        m_server->rejectRefresh = true;
        bool done = false;
        bool result = true;
        a->auth.renew([&](bool ok) { done = true; result = ok; });
        QTRY_VERIFY_WITH_TIMEOUT(done, kWait);
        QVERIFY(!result);
        QCOMPARE(a->auth.state(), YouTubeAuth::State::Expired);
        QVERIFY(a->auth.accessToken().isEmpty());
        QVERIFY(a->auth.message().contains(QStringLiteral("abgelaufen")));
        // Kein weiterer Versuch, bis der Nutzer sich neu anmeldet
        bool again = true;
        a->auth.renew([&again](bool ok) { again = ok; });
        QVERIFY(!again);
        QTest::qWait(300);
        QCOMPARE(m_server->count(QStringLiteral("/token"), QStringLiteral("refresh_token")), 1);
        // Neu anmelden hilft
        m_server->rejectRefresh = false;
        QVERIFY(login(*a));
    }

    void refreshNetworkError()
    {
        auto a = account();
        QVERIFY(login(*a));
        m_server->failToken = 2;
        bool first = true;
        a->auth.renew([&first](bool ok) { first = ok; });
        QTRY_COMPARE_WITH_TIMEOUT(a->auth.state(), YouTubeAuth::State::Error, kWait);
        QVERIFY(!first);
        QVERIFY(a->auth.message().contains(QStringLiteral("Neuer Versuch")));
        QTRY_COMPARE_WITH_TIMEOUT(a->auth.state(), YouTubeAuth::State::Ok, kWait);
        QCOMPARE(m_server->count(QStringLiteral("/token"), QStringLiteral("refresh_token")), 3);
        QCOMPARE(a->auth.accessToken(), m_server->latestToken()->access);
    }

    // Start des Kerns: gültiges Token ohne Anfrage übernehmen; bald ablaufendes zuerst erneuern.
    void loadStored()
    {
        {
            auto a = account();
            QVERIFY(login(*a));
            QTRY_VERIFY_WITH_TIMEOUT(!storedToken(a->path).isEmpty(), kWait);
        }
        const int requests = int(m_server->log.size());
        auto b = account();
        b->auth.load();
        QTRY_COMPARE_WITH_TIMEOUT(b->auth.state(), YouTubeAuth::State::Ok, kWait);
        QCOMPARE(b->auth.channelTitle(), QStringLiteral("Testkanal"));
        QCOMPARE(b->auth.accessToken(), m_server->latestToken()->access);
        QCOMPARE(int(m_server->log.size()), requests);

        // Mit grosser Reserve gilt das Token als bald abgelaufen: erst erneuern, dann Ok
        YouTubeAuth::Timing timing = fastTiming();
        timing.refreshMargin = 2 * 3600 * 1000;
        auto c = account(timing);
        c->auth.load();
        QCOMPARE(c->auth.state(), YouTubeAuth::State::Checking);
        QTRY_COMPARE_WITH_TIMEOUT(c->auth.state(), YouTubeAuth::State::Ok, kWait);
        QCOMPARE(m_server->count(QStringLiteral("/token"), QStringLiteral("refresh_token")), 1);
        QCOMPARE(c->auth.accessToken(), m_server->latestToken()->access);
    }

    void loadUnreadableOrMissing()
    {
        auto a = account();
        a->auth.load();
        QCOMPARE(a->auth.state(), YouTubeAuth::State::Off);

        QFile f(a->path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray("{\"access_token\":\"x\"}").toBase64());
        f.close();
        a->auth.load();
        QTRY_COMPARE_WITH_TIMEOUT(a->auth.state(), YouTubeAuth::State::Error, kWait);
        QVERIFY(a->auth.message().contains(QStringLiteral("nicht lesbar")));
    }

    void logout()
    {
        auto a = account();
        QVERIFY(login(*a));
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(a->path), kWait);
        const QString refresh = m_server->latestToken()->refresh;
        a->auth.logout();
        QCOMPARE(a->auth.state(), YouTubeAuth::State::Off);
        QVERIFY(a->auth.accessToken().isEmpty());
        QVERIFY(a->auth.channelId().isEmpty());
        QVERIFY(!QFile::exists(a->path));
        QTRY_VERIFY_WITH_TIMEOUT(m_server->latestToken()->revoked, kWait);
        QCOMPARE(m_server->requestsTo(QStringLiteral("/revoke")).last().formValue(QStringLiteral("token")), refresh);
    }

    // Fehlt das Recht (Nutzer hat es abgewählt): angemeldet, aber mit Meldung.
    void missingScope()
    {
        m_server->grantedScope = QStringLiteral("openid");
        auto a = account();
        QVERIFY(login(*a));
        QVERIFY(a->auth.message().contains(QStringLiteral("fehlt")));
    }
};

QTEST_GUILESS_MAIN(TestYouTubeLogin)
#include "tst_youtubeanmeldung.moc"
