// Tests der Farbwahl mit Kanalpunkten im Kern (P16 B6, Plan P16 5.3 und 5.4): dss-core als eigener
// Prozess gegen den Testserver tests/twitchtestserver.h (--twitch-testserver), ein Fenster als roher
// Socket, nie gegen Twitch.
// - Anlegen per color_rewards_create: fünf eigene Belohnungen, eine fremde mit gleichem Titel wird
//   übernommen (foreign), Titel, Kosten, Farbe, Warteschlange;
// - Einlösung über EventSub: gezählt, Ziel, erledigt (PATCH FULFILLED); doppelte Einlösung zählt nicht;
//   fremde Belohnung: gezählt, nicht erledigt;
// - Neustart behält den Stand (farbwahl.json); offene Einlösungen werden beim Anmelden nachgeholt
//   (über mehrere Seiten) und erledigt; neue Kosten gehen an die eigenen Belohnungen auf Twitch;
// - color_vote_reset und dss-cli farbwahl / farbwahl-zuruecksetzen;
// - ungültige farbwahl.json: gemeldet, nicht überschrieben, Zurücksetzen abgewiesen;
// - P16 B9: Probelauf (--vorfuehrung, Marke demo, dss-cli probelauf-farbe) zählt, erledigt nie;
// - P17 B1: Durchlauf («Automatisch»), Wechsel ohne Sprung, Neustart, dss-cli farbwahl-modus;
// - P17 B2: Belohnungen im Durchlauf pausiert (is_paused), sonst freigegeben, fremde unberührt, nie mit
//   --vorfuehrung.
// Eigener Datenordner, eigener Ordner der Einstellungen; das Token legt systemd-creds --user ab (wie
// tst_kerntwitch).

#include "actionprotocol.h"
#include "backgroundcolors.h"
#include "colorvote.h"
#include "event.h"
#include "prozesshilfe.h"
#include "protocol.h"
#include "twitchtestserver.h"
#include "version.h"

#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>

using namespace dss;
using testhelp::TwitchTestServer;
using testhelp::TwitchTestUser;

namespace {

constexpr int kWait = 15000;
const TwitchTestUser kChannelUser{QStringLiteral("100000001"), QStringLiteral("testkanal")};

QJsonObject testFile(const QString &name)
{
    QFile f(QStringLiteral(DSS_TEST_TWITCH_DIR "/") + name);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

QByteArray readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// Fenster als roher Socket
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
        hello.program = QStringLiteral("tst_kernfarbwahl");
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
    std::optional<ColorVoteInfo> vote() const
    {
        ColorVoteInfo info;
        QString error;
        const QJsonObject m = latest(msg::kColorVote);
        if (m.isEmpty() || !parseColorVoteMessage(m, &info, &error))
            return std::nullopt;
        return info;
    }
    qint64 points(const char *color) const
    {
        const auto v = vote();
        return v ? v->points.value(QString::fromLatin1(color), -1) : -1;
    }
    QString rewardState(const char *color) const
    {
        const auto v = vote();
        return v ? v->rewards.value(QString::fromLatin1(color)).state : QString();
    }
    QString channelState() const
    {
        TwitchStatusInfo info;
        QString error;
        const QJsonObject m = latest(msg::kTwitchStatus);
        return !m.isEmpty() && parseTwitchStatus(m, &info, &error) ? info.channel.state : QString();
    }
    QString twitchConnection() const
    {
        return latest(msg::kConnections).value(QStringLiteral("twitch")).toString();
    }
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
    void close() { m_socket.abort(); }

private:
    void read()
    {
        m_lines.append(m_socket.readAll());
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
        return ok;
    }
    QString log() const { return m_log; }

private:
    std::unique_ptr<QProcess> m_process;
    QString m_log;
};

QString twitchConfigHome()
{
    const QString home = testhelp::testConfigHome();
    QFile ini(home + QStringLiteral("/dons-streaming-studio-entwicklung/kern.ini"));
    if (ini.open(QIODevice::Append))
        ini.write("[twitch]\naktiv=ja\nclient-id=testclient\n");
    return home;
}

const TwitchTestServer::Reward *rewardTitled(const TwitchTestServer &server, const QString &title)
{
    for (const TwitchTestServer::Reward &r : server.rewards) {
        if (r.title == title)
            return &r;
    }
    return nullptr;
}

} // namespace

class TestCoreColorVote : public QObject
{
    Q_OBJECT

private slots:
    void createCountFulfillRestart()
    {
        TwitchTestServer server;
        server.deviceInterval = 1;
        QVERIFY(server.start());
        const QString greenForeign = server.addForeignReward(QStringLiteral("Farbe: Grün"), 250);
        const QStringList args{QStringLiteral("--twitch-testserver"), server.baseUrl().toString()};
        QTemporaryDir data;
        const auto runtime = testhelp::runtimeDir();
        QVERIFY(data.isValid() && runtime->isValid());
        const QString socketPath = runtime->filePath(QStringLiteral("kern.sock"));
        const QString configHome = twitchConfigHome();
        const QString voteFile = data.filePath(QStringLiteral("farbwahl.json"));
        QString redId;
        QString blueId;

        {
            Core core(data.path(), socketPath, configHome, args);
            QVERIFY2(core.waitForLog(QStringLiteral("Twitch: eingeschaltet")), qPrintable(core.log()));
            Window window;
            QVERIFY(QTest::qWaitFor([&] { return window.open(socketPath); }, kWait));
            QTRY_VERIFY_WITH_TIMEOUT(window.vote().has_value(), kWait);
            QVERIFY(!window.vote()->hue.has_value());
            QCOMPARE(window.vote()->cost, 250);
            QCOMPARE(window.vote()->halfLifeMinutes, 30);
            QCOMPARE(window.rewardState("red"), QStringLiteral("missing"));

            // Ohne angemeldeten Kanal: abgewiesen, nichts angelegt
            window.send(colorVoteRequestMessage(msg::kColorRewardsCreate, 1));
            QTRY_VERIFY_WITH_TIMEOUT(window.result(1).has_value(), kWait);
            QVERIFY(!window.result(1)->ok);
            QVERIFY2(window.result(1)->message.contains(QStringLiteral("nicht bei Twitch angemeldet")),
                     qPrintable(window.result(1)->message));
            QCOMPARE(server.rewards.size(), 1);

            window.send(twitchAccountRequestMessage(msg::kTwitchLoginStart, {2, QStringLiteral("channel")}));
            QVERIFY(QTest::qWaitFor([&] { return server.approveLatest(kChannelUser); }, kWait));
            QTRY_COMPARE_WITH_TIMEOUT(window.twitchConnection(), QStringLiteral("connected"), kWait);

            // Anlegen: fünf eigene, Grün fremd (gleicher Titel)
            window.send(colorVoteRequestMessage(msg::kColorRewardsCreate, 3));
            QTRY_VERIFY_WITH_TIMEOUT(window.result(3).has_value(), kWait);
            QVERIFY2(window.result(3)->ok, qPrintable(window.result(3)->message));
            QCOMPARE(server.rewards.size(), 6);
            for (const char *title : {"Farbe: Rot", "Farbe: Orange", "Farbe: Türkis", "Farbe: Blau", "Farbe: Violett"}) {
                const TwitchTestServer::Reward *r = rewardTitled(server, QString::fromUtf8(title));
                QVERIFY2(r, title);
                QCOMPARE(r->clientId, QStringLiteral("testclient"));
                QCOMPARE(r->cost, 250);
                QVERIFY(QRegularExpression(QStringLiteral("^#[0-9A-F]{6}$"))
                            .match(r->body.value(QStringLiteral("background_color")).toString()).hasMatch());
                QCOMPARE(r->body.value(QStringLiteral("should_redemptions_skip_request_queue")).toBool(true), false);
                QCOMPARE(r->body.value(QStringLiteral("is_user_input_required")).toBool(true), false);
                QVERIFY(r->body.value(QStringLiteral("prompt")).toString().startsWith(QStringLiteral("Färbt den Hintergrund.")));
            }
            redId = rewardTitled(server, QStringLiteral("Farbe: Rot"))->id;
            blueId = rewardTitled(server, QStringLiteral("Farbe: Blau"))->id;
            QTRY_COMPARE_WITH_TIMEOUT(window.rewardState("green"), QStringLiteral("foreign"), kWait);
            QCOMPARE(window.rewardState("red"), QStringLiteral("created"));
            QCOMPARE(window.rewardState("violet"), QStringLiteral("created"));

            // Ein zweites Anlegen legt nichts doppelt an
            window.send(colorVoteRequestMessage(msg::kColorRewardsCreate, 4));
            QTRY_VERIFY_WITH_TIMEOUT(window.result(4).has_value(), kWait);
            QVERIFY(window.result(4)->ok);
            QCOMPARE(server.rewards.size(), 6);

            // Einlösung Rot: gezählt, Ziel 25 Grad, erledigt
            const QJsonObject file = testFile(QStringLiteral("reward_redemption.json"));
            server.redemptions.append({QStringLiteral("einloesung-rot-1"), redId, 250, QStringLiteral("UNFULFILLED"),
                                       QDateTime::currentDateTimeUtc()});
            server.sendNotification(server.latestSession(),
                                    server.redemptionNotification(QStringLiteral("einloesung-rot-1"), redId, 250, file),
                                    QStringLiteral("farbwahl-1"));
            QTRY_COMPARE_WITH_TIMEOUT(window.points("red"), 250, kWait);
            QVERIFY(window.vote()->hue.has_value());
            QCOMPARE(*window.vote()->hue, 25.0);
            // P17b-3: das erste Ziel läuft vom festen Farbton (195) dorthin
            QCOMPARE(window.vote()->fromHue, 195.0);
            QTRY_COMPARE_WITH_TIMEOUT(server.fulfilled, QStringList{QStringLiteral("einloesung-rot-1")}, kWait);
            QTest::qWait(int(dss::kHueTransitionMs) + 100);

            // Dieselbe Einlösung noch einmal (neue Nachricht): zählt nicht
            server.sendNotification(server.latestSession(),
                                    server.redemptionNotification(QStringLiteral("einloesung-rot-1"), redId, 250, file),
                                    QStringLiteral("farbwahl-2"));
            QVERIFY(core.waitForLog(QStringLiteral("schon gezählt")));
            QCOMPARE(window.points("red"), 250);

            // Fremde Belohnung Grün: gezählt, nicht erledigt; Ziel wandert zu Grün (zuletzt Punkte)
            server.sendNotification(server.latestSession(),
                                    server.redemptionNotification(QStringLiteral("einloesung-gruen-1"), greenForeign, 250, file),
                                    QStringLiteral("farbwahl-3"));
            QTRY_COMPARE_WITH_TIMEOUT(window.points("green"), 250, kWait);
            QCOMPARE(*window.vote()->hue, 145.0);
            QCOMPARE(window.vote()->fromHue, 25.0);
            QCOMPARE(window.vote()->transitionMs, 4000);
            QVERIFY(window.vote()->elapsedMs < 4000);
            QCOMPARE(server.fulfilled.size(), 1);

            window.close();
            QVERIFY2(core.stop(), qPrintable(core.log()));
        }

        // Stand in farbwahl.json
        ColorVoteData saved;
        QString error;
        QVERIFY2(parseColorVote(readFile(voteFile), &saved, &error), qPrintable(error));
        QCOMPARE(saved.counted, (QStringList{QStringLiteral("einloesung-rot-1"), QStringLiteral("einloesung-gruen-1")}));
        QCOMPARE(saved.rewards.size(), 6);
        QCOMPARE(saved.rewards.value(VoteColor::Green), (ColorReward{greenForeign, RewardOrigin::Foreign}));
        QCOMPARE(saved.rewards.value(VoteColor::Red), (ColorReward{redId, RewardOrigin::Studio}));
        QCOMPARE(saved.hue, std::optional<double>(145.0));

        // Neustart: Stand bleibt; drei verpasste Einlösungen Blau (zwei Seiten) werden nachgeholt
        server.redemptionPageSize = 2;
        for (int i = 1; i <= 3; ++i)
            server.redemptions.append({QStringLiteral("einloesung-blau-%1").arg(i), blueId, 100, QStringLiteral("UNFULFILLED"),
                                       QDateTime::currentDateTimeUtc().addSecs(-1)});
        {
            Core core(data.path(), socketPath, configHome, args);
            Window window;
            QVERIFY(QTest::qWaitFor([&] { return window.open(socketPath); }, kWait));
            QTRY_VERIFY_WITH_TIMEOUT(window.vote().has_value(), kWait);
            QCOMPARE(window.points("red"), 250);
            QCOMPARE(window.points("green"), 250);
            QCOMPARE(window.rewardState("green"), QStringLiteral("foreign"));
            // Blau hat jetzt am meisten: Ziel 255 Grad, Übergang ab 145
            QTRY_COMPARE_WITH_TIMEOUT(window.points("blue"), 300, kWait);
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->hue.value_or(-1), 255.0, kWait);
            QCOMPARE(window.vote()->fromHue, 145.0);
            QTRY_COMPARE_WITH_TIMEOUT(server.fulfilled.size(), 4, kWait);
            QVERIFY(server.fulfilled.contains(QStringLiteral("einloesung-blau-3")));
            QVERIFY2(core.log().contains(QStringLiteral("3 offene Einlösungen von blue nachgeholt, 3 neu gezählt")),
                     qPrintable(core.log()));

            // Neue Kosten: an die fünf eigenen Belohnungen, die fremde bleibt
            SettingsUpdate update;
            update.requestId = 5;
            update.colorVoteCost = 300;
            window.send(settingsUpdateMessage(update));
            QTRY_VERIFY_WITH_TIMEOUT(window.result(5).has_value(), kWait);
            QVERIFY2(window.result(5)->ok, qPrintable(window.result(5)->message));
            QTRY_COMPARE_WITH_TIMEOUT(server.rewardPatches.size(), 5, kWait);
            QCOMPARE(rewardTitled(server, QStringLiteral("Farbe: Rot"))->cost, 300);
            QCOMPARE(rewardTitled(server, QStringLiteral("Farbe: Grün"))->cost, 250);
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->cost, 300, kWait);

            // dss-cli farbwahl zeigt den Stand
            testhelp::CliResult cli = testhelp::runCliOnly({QStringLiteral("farbwahl"), QStringLiteral("--verbindung"), socketPath});
            QCOMPARE(cli.exitCode, 0);
            QVERIFY2(cli.out.contains(QStringLiteral("Ziel: 255.0 Grad")), qPrintable(cli.out));
            QVERIFY2(cli.out.contains(QStringLiteral("Grün: 250 Punkte, Belohnung foreign")), qPrintable(cli.out));

            // Zurücksetzen: Punkte und Ziel leer, Belohnungen bleiben
            window.send(colorVoteRequestMessage(msg::kColorVoteReset, 6));
            QTRY_VERIFY_WITH_TIMEOUT(window.result(6).has_value(), kWait);
            QVERIFY(window.result(6)->ok);
            QTRY_VERIFY_WITH_TIMEOUT(!window.vote()->hue.has_value(), kWait);
            QCOMPARE(window.points("blue"), 0);
            QCOMPARE(window.rewardState("red"), QStringLiteral("created"));
            cli = testhelp::runCliOnly({QStringLiteral("farbwahl-zuruecksetzen"), QStringLiteral("--verbindung"), socketPath});
            QCOMPARE(cli.exitCode, 0);
            cli = testhelp::runCliOnly({QStringLiteral("farbwahl"), QStringLiteral("--verbindung"), socketPath});
            QVERIFY2(cli.out.contains(QStringLiteral("Ziel: keines")), qPrintable(cli.out));

            window.close();
            QVERIFY2(core.stop(), qPrintable(core.log()));
        }
        QVERIFY2(parseColorVote(readFile(voteFile), &saved, &error), qPrintable(error));
        QVERIFY(!saved.hue.has_value());
        QCOMPARE(saved.counted.size(), 5);
        QCOMPARE(saved.rewards.size(), 6);
    }

    // P16 B9 (Plan 5.5): Probelauf mit --vorfuehrung. Einlösungen mit der Marke demo zählen (auch mit den
    // festen Kennungen vorfuehrung-…), werden aber nie erledigt; eine echte daneben schon (Gegenprobe).
    void demoCountsWithoutPatch()
    {
        TwitchTestServer server;
        server.deviceInterval = 1;
        QVERIFY(server.start());
        // P16 V1: Seit A9 erlaubt --vorfuehrung nur demo_event; die Ereignisse hier (auch die echte
        // Gegenprobe) gehen über test_event.
        const QStringList args{QStringLiteral("--twitch-testserver"), server.baseUrl().toString(),
                               QStringLiteral("--vorfuehrung"), QStringLiteral("--testereignisse")};
        QTemporaryDir data;
        const auto runtime = testhelp::runtimeDir();
        QVERIFY(data.isValid() && runtime->isValid());
        const QString socketPath = runtime->filePath(QStringLiteral("kern.sock"));
        Core core(data.path(), socketPath, twitchConfigHome(), args);
        QVERIFY2(core.waitForLog(QStringLiteral("Twitch: eingeschaltet")), qPrintable(core.log()));
        Window window;
        QVERIFY(QTest::qWaitFor([&] { return window.open(socketPath); }, kWait));
        window.send(twitchAccountRequestMessage(msg::kTwitchLoginStart, {1, QStringLiteral("channel")}));
        QVERIFY(QTest::qWaitFor([&] { return server.approveLatest(kChannelUser); }, kWait));
        QTRY_COMPARE_WITH_TIMEOUT(window.twitchConnection(), QStringLiteral("connected"), kWait);
        window.send(colorVoteRequestMessage(msg::kColorRewardsCreate, 2));
        QTRY_VERIFY_WITH_TIMEOUT(window.result(2).has_value(), kWait);
        QVERIFY2(window.result(2)->ok, qPrintable(window.result(2)->message));
        const QString redId = rewardTitled(server, QStringLiteral("Farbe: Rot"))->id;

        // P17 B2: Durchlauf mit --vorfuehrung pausiert die Belohnungen nicht (kein PATCH), zurück auch nicht
        SettingsUpdate update;
        update.requestId = 20;
        update.colorMode = ReglerMode::Auto;
        window.send(settingsUpdateMessage(update));
        QVERIFY2(core.waitForLog(QStringLiteral("Farbwahl: Belohnungen nicht pausiert (--vorfuehrung)")), qPrintable(core.log()));
        QTRY_COMPARE_WITH_TIMEOUT(window.vote()->mode, ReglerMode::Auto, kWait);
        QVERIFY(!window.vote()->rewardsPaused);
        update.requestId = 21;
        update.colorMode = ReglerMode::Points;
        window.send(settingsUpdateMessage(update));
        QTRY_COMPARE_WITH_TIMEOUT(window.vote()->mode, ReglerMode::Points, kWait);
        // P17b-1: «Fest» ebenso
        update.requestId = 22;
        update.colorMode = ReglerMode::Fixed;
        window.send(settingsUpdateMessage(update));
        QTRY_COMPARE_WITH_TIMEOUT(window.vote()->mode, ReglerMode::Fixed, kWait);
        QVERIFY(!window.vote()->rewardsPaused);
        update.requestId = 23;
        update.colorMode = ReglerMode::Points;
        window.send(settingsUpdateMessage(update));
        QTRY_COMPARE_WITH_TIMEOUT(window.vote()->mode, ReglerMode::Points, kWait);

        const auto redeemed = [&](const QString &id, const QString &rewardId, int cost, std::optional<bool> demo) {
            QJsonObject d{{QStringLiteral("redemption_id"), id}, {QStringLiteral("user_id"), QStringLiteral("1")},
                          {QStringLiteral("user_login"), QStringLiteral("zuschauer")}, {QStringLiteral("user_name"), QStringLiteral("Zuschauer")},
                          {QStringLiteral("user_input"), QString()}, {QStringLiteral("reward_id"), rewardId},
                          {QStringLiteral("reward_title"), QStringLiteral("Farbe")}, {QStringLiteral("reward_cost"), cost},
                          {QStringLiteral("status"), QStringLiteral("unfulfilled")}};
            if (demo)
                d.insert(QStringLiteral("demo"), *demo);
            server.redemptions.append({id, rewardId, cost, QStringLiteral("UNFULFILLED"), QDateTime::currentDateTimeUtc()});
            return events::eventToJson({QUuid::createUuid(), QStringLiteral("twitch.reward_redeemed"), QString(),
                                        QDateTime::currentDateTimeUtc(), QString(), d});
        };
        const auto post = [&](qint64 requestId, const QJsonObject &event) {
            window.send(actionsRequestMessage({requestId, QString::fromLatin1(msg::kTestEvent), {{QStringLiteral("event"), event}}}));
        };

        // Eigene Belohnung Rot mit demo: gezählt, nicht erledigt
        post(3, redeemed(QStringLiteral("demo-rot-1"), redId, 250, true));
        QTRY_VERIFY_WITH_TIMEOUT(window.result(3).has_value(), kWait);
        QVERIFY2(window.result(3)->ok, qPrintable(window.result(3)->message));
        QTRY_COMPARE_WITH_TIMEOUT(window.points("red"), 250, kWait);
        QVERIFY(core.log().contains(QStringLiteral("Probelauf-Einlösung gezählt, red, 250 Punkte")));
        // Marke nur true; feste Kennung ohne Marke zählt nicht
        post(4, redeemed(QStringLiteral("demo-falsch"), redId, 250, false));
        QTRY_VERIFY_WITH_TIMEOUT(window.result(4).has_value(), kWait);
        QVERIFY(!window.result(4)->ok);
        post(5, redeemed(QStringLiteral("ohne-marke"), demoRewardId(VoteColor::Violet), 500, std::nullopt));
        QTRY_VERIFY_WITH_TIMEOUT(window.result(5).has_value(), kWait);
        QVERIFY(window.result(5)->ok);

        // dss-cli probelauf-farbe: zweimal Blau mit 300, Türkis mit den Kosten aus kern.ini, Violett 100
        testhelp::CliResult cli = testhelp::runCliOnly({QStringLiteral("probelauf-farbe"), QStringLiteral("blau"), QStringLiteral("300"),
                                                        QStringLiteral("--anzahl"), QStringLiteral("2"), QStringLiteral("--abstand"),
                                                        QStringLiteral("50"), QStringLiteral("--verbindung"), socketPath});
        QVERIFY2(cli.exitCode == 0, qPrintable(cli.err));
        QVERIFY2(cli.out.contains(QStringLiteral("Einlösung 2 von 2: Blau, 300 Punkte")), qPrintable(cli.out));
        cli = testhelp::runCliOnly({QStringLiteral("probelauf-farbe"), QStringLiteral("Türkis"), QStringLiteral("--verbindung"), socketPath});
        QVERIFY2(cli.exitCode == 0, qPrintable(cli.err));
        cli = testhelp::runCliOnly({QStringLiteral("probelauf-farbe"), QStringLiteral("violett"), QStringLiteral("100"),
                                    QStringLiteral("--verbindung"), socketPath});
        QVERIFY2(cli.exitCode == 0, qPrintable(cli.err));
        QTRY_COMPARE_WITH_TIMEOUT(window.points("blue"), 600, kWait);
        QTRY_COMPARE_WITH_TIMEOUT(window.points("turquoise"), 250, kWait);
        QTRY_COMPARE_WITH_TIMEOUT(window.points("violet"), 100, kWait); // ohne Marke nicht gezählt
        // Spitze Blau mit Nachbarn Türkis und Violett: zwischen Türkis und Blau
        QVERIFY(window.vote()->hue.has_value());
        QVERIFY2(*window.vote()->hue > 195 && *window.vote()->hue < 255, qPrintable(QString::number(*window.vote()->hue)));
        cli = testhelp::runCliOnly({QStringLiteral("probelauf-farbe"), QStringLiteral("gelb"), QStringLiteral("--verbindung"), socketPath});
        QCOMPARE(cli.exitCode, 2);

        // Gegenprobe: echte Einlösung Rot wird erledigt, die mit demo nicht
        post(6, redeemed(QStringLiteral("echt-rot-1"), redId, 250, std::nullopt));
        QTRY_COMPARE_WITH_TIMEOUT(server.fulfilled, QStringList{QStringLiteral("echt-rot-1")}, kWait);
        QTRY_COMPARE_WITH_TIMEOUT(window.points("red"), 500, kWait);
        QVERIFY(!core.log().contains(QStringLiteral("nicht erledigt")));

        window.close();
        QVERIFY2(core.stop(), qPrintable(core.log()));
        QCOMPARE(server.fulfilled, QStringList{QStringLiteral("echt-rot-1")});
        QCOMPARE(server.rewardPatches.size(), 0);
        for (const TwitchTestServer::Reward &r : std::as_const(server.rewards))
            QVERIFY(!r.paused);
    }

    // P17 B2 (Plan P17 3.2): Im Durchlauf (P17b-1: und im Modus «Fest») sind die eigenen Belohnungen auf
    // Twitch pausiert, sonst freigegeben: nach dem Anlegen im Durchlauf, bei jedem Wechsel und beim
    // Anmelden nach einem Neustart.
    // Die fremde bleibt unberührt.
    void pauseRewards()
    {
        TwitchTestServer server;
        server.deviceInterval = 1;
        QVERIFY(server.start());
        const QString greenForeign = server.addForeignReward(QStringLiteral("Farbe: Grün"), 250);
        const QStringList args{QStringLiteral("--twitch-testserver"), server.baseUrl().toString()};
        QTemporaryDir data;
        const auto runtime = testhelp::runtimeDir();
        QVERIFY(data.isValid() && runtime->isValid());
        const QString socketPath = runtime->filePath(QStringLiteral("kern.sock"));
        const QString configHome = twitchConfigHome();
        // Anzahl PATCH mit is_paused = value
        const auto pausePatches = [&server](bool value) {
            return int(std::count_if(server.rewardPatches.cbegin(), server.rewardPatches.cend(),
                                     [value](const TwitchTestServer::WriteRecord &p) {
                return p.body.contains(QStringLiteral("is_paused")) && p.body.value(QStringLiteral("is_paused")).toBool() == value;
            }));
        };
        // Alle eigenen Belohnungen auf dem Testserver haben diesen Stand
        const auto ownPaused = [&server](bool value) {
            return std::all_of(server.rewards.cbegin(), server.rewards.cend(), [value](const TwitchTestServer::Reward &r) {
                return r.clientId != QLatin1String("testclient") || r.paused == value;
            });
        };
        const auto setMode = [](Window &window, qint64 requestId, ReglerMode mode) {
            SettingsUpdate u;
            u.requestId = requestId;
            u.colorMode = mode;
            window.send(settingsUpdateMessage(u));
        };

        {
            Core core(data.path(), socketPath, configHome, args);
            QVERIFY2(core.waitForLog(QStringLiteral("Twitch: eingeschaltet")), qPrintable(core.log()));
            Window window;
            QVERIFY(QTest::qWaitFor([&] { return window.open(socketPath); }, kWait));
            QTRY_VERIFY_WITH_TIMEOUT(window.vote().has_value(), kWait);
            window.send(twitchAccountRequestMessage(msg::kTwitchLoginStart, {1, QStringLiteral("channel")}));
            QVERIFY(QTest::qWaitFor([&] { return server.approveLatest(kChannelUser); }, kWait));
            QTRY_COMPARE_WITH_TIMEOUT(window.twitchConnection(), QStringLiteral("connected"), kWait);

            // Durchlauf vor dem Anlegen: keine eigenen Belohnungen, nichts zu pausieren
            setMode(window, 2, ReglerMode::Auto);
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->mode, ReglerMode::Auto, kWait);
            QVERIFY(!window.vote()->rewardsPaused);

            // Anlegen im Durchlauf: fünf eigene, danach pausiert; Grün fremd
            window.send(colorVoteRequestMessage(msg::kColorRewardsCreate, 3));
            QTRY_VERIFY_WITH_TIMEOUT(window.result(3).has_value(), kWait);
            QVERIFY2(window.result(3)->ok, qPrintable(window.result(3)->message));
            QTRY_COMPARE_WITH_TIMEOUT(pausePatches(true), 5, kWait);
            QVERIFY(ownPaused(true));
            QTRY_VERIFY_WITH_TIMEOUT(window.vote()->rewardsPaused, kWait);
            QCOMPARE(window.rewardState("green"), QStringLiteral("foreign"));

            // Zurück auf «Kanalpunkte»: freigegeben
            setMode(window, 4, ReglerMode::Points);
            QTRY_COMPARE_WITH_TIMEOUT(pausePatches(false), 5, kWait);
            QVERIFY(ownPaused(false));
            QTRY_VERIFY_WITH_TIMEOUT(!window.vote()->rewardsPaused, kWait);

            // Wieder «Automatisch»: pausiert
            setMode(window, 5, ReglerMode::Auto);
            QTRY_COMPARE_WITH_TIMEOUT(pausePatches(true), 10, kWait);
            QTRY_VERIFY_WITH_TIMEOUT(window.vote()->rewardsPaused, kWait);
            QVERIFY(core.log().contains(QStringLiteral("Farbwahl: red auf Twitch pausiert")));

            // P17b-1: über «Kanalpunkte» (freigegeben) auf «Fest»: pausiert wie im Durchlauf
            setMode(window, 6, ReglerMode::Points);
            QTRY_COMPARE_WITH_TIMEOUT(pausePatches(false), 10, kWait);
            QTRY_VERIFY_WITH_TIMEOUT(!window.vote()->rewardsPaused, kWait);
            setMode(window, 7, ReglerMode::Fixed);
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->mode, ReglerMode::Fixed, kWait);
            QTRY_COMPARE_WITH_TIMEOUT(pausePatches(true), 15, kWait);
            QVERIFY(ownPaused(true));
            QTRY_VERIFY_WITH_TIMEOUT(window.vote()->rewardsPaused, kWait);

            // Die fremde bleibt unberührt
            QCOMPARE(server.rewardPatches.size(), 25);
            for (const TwitchTestServer::WriteRecord &p : std::as_const(server.rewardPatches))
                QVERIFY(p.query.queryItemValue(QStringLiteral("id")) != greenForeign);
            QVERIFY(!rewardTitled(server, QStringLiteral("Farbe: Grün"))->paused);
            window.close();
            QVERIFY2(core.stop(), qPrintable(core.log()));
        }

        // Während der Kern aus war, auf Twitch freigegeben: beim Anmelden nach dem Neustart wieder pausiert
        for (TwitchTestServer::Reward &r : server.rewards)
            r.paused = false;
        {
            Core core(data.path(), socketPath, configHome, args);
            Window window;
            QVERIFY(QTest::qWaitFor([&] { return window.open(socketPath); }, kWait));
            QTRY_VERIFY_WITH_TIMEOUT(window.vote().has_value(), kWait);
            QCOMPARE(window.vote()->mode, ReglerMode::Fixed); // P17b-1: Neustart im Modus «Fest»
            QTRY_COMPARE_WITH_TIMEOUT(pausePatches(true), 20, kWait);
            QVERIFY(ownPaused(true));
            QTRY_VERIFY_WITH_TIMEOUT(window.vote()->rewardsPaused, kWait);
            window.close();
            QVERIFY2(core.stop(), qPrintable(core.log()));
        }
        QCOMPARE(server.rewardPatches.size(), 30);
        QVERIFY(!rewardTitled(server, QStringLiteral("Farbe: Grün"))->paused);
    }

    // Ungültige farbwahl.json: gemeldet, nie überschrieben, Zurücksetzen abgewiesen
    void invalidFileUntouched()
    {
        QTemporaryDir data;
        const auto runtime = testhelp::runtimeDir();
        QVERIFY(data.isValid() && runtime->isValid());
        const QString voteFile = data.filePath(QStringLiteral("farbwahl.json"));
        const QByteArray broken = "{\"format_version\": 1";
        QFile f(voteFile);
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write(broken) == broken.size());
        f.close();
        const QString socketPath = runtime->filePath(QStringLiteral("kern.sock"));
        Core core(data.path(), socketPath, testhelp::testConfigHome(), {});
        Window window;
        QVERIFY(QTest::qWaitFor([&] { return window.open(socketPath); }, kWait));
        QTRY_VERIFY_WITH_TIMEOUT(window.vote().has_value(), kWait);
        QVERIFY(!window.vote()->fileError.isEmpty());
        window.send(colorVoteRequestMessage(msg::kColorVoteReset, 1));
        QTRY_VERIFY_WITH_TIMEOUT(window.result(1).has_value(), kWait);
        QVERIFY(!window.result(1)->ok);
        // P16 B9: ohne --vorfuehrung kein Probelauf
        const testhelp::CliResult cli = testhelp::runCliOnly({QStringLiteral("probelauf-farbe"), QStringLiteral("rot"),
                                                              QStringLiteral("--verbindung"), socketPath});
        QCOMPARE(cli.exitCode, 1);
        QVERIFY2(cli.err.contains(QStringLiteral("nur mit dss-core --vorfuehrung")), qPrintable(cli.err));
        window.close();
        QVERIFY2(core.stop(), qPrintable(core.log()));
        QVERIFY(core.log().contains(QStringLiteral("farbwahl.json ungültig")));
        QCOMPARE(readFile(voteFile), broken);
    }

    // P17 B1 (Plan P17 3.1 bis 3.3): Durchlauf. Wechsel ohne Sprung (Anker beim gezeigten Farbton, auch
    // mitten im Übergang), Einlösungen zählen im Durchlauf, wirken aber nicht, neue Runde ohne Sprung,
    // zurück zum Ziel mit Gewicht (Übergang), ohne Gewicht stehen bleiben, Neustart beim gespeicherten
    // Ziel; dss-cli farbwahl und farbwahl-modus. Einlösungen als Probelauf über test_event, ohne Twitch.
    // Zeitpunkte im Kern kennt der Test nicht genau: Er prüft gegen Grenzen aus seinen eigenen Uhren
    // (frühester und spätester möglicher Zeitpunkt), die Formeln sind monoton.
    void autoCycle()
    {
        QTemporaryDir data;
        const auto runtime = testhelp::runtimeDir();
        QVERIFY(data.isValid() && runtime->isValid());
        const QString socketPath = runtime->filePath(QStringLiteral("kern.sock"));
        const QString configHome = testhelp::testConfigHome();
        const QString voteFile = data.filePath(QStringLiteral("farbwahl.json"));
        const QStringList args{QStringLiteral("--vorfuehrung"), QStringLiteral("--testereignisse")};
        const auto redeem = [](Window &window, qint64 requestId, VoteColor color, int cost) {
            const QJsonObject d{{QStringLiteral("redemption_id"), QStringLiteral("b1-%1").arg(requestId)},
                                {QStringLiteral("user_id"), QStringLiteral("1")},
                                {QStringLiteral("user_login"), QStringLiteral("zuschauer")},
                                {QStringLiteral("user_name"), QStringLiteral("Zuschauer")},
                                {QStringLiteral("user_input"), QString()}, {QStringLiteral("reward_id"), demoRewardId(color)},
                                {QStringLiteral("reward_title"), QStringLiteral("Farbe")}, {QStringLiteral("reward_cost"), cost},
                                {QStringLiteral("status"), QStringLiteral("unfulfilled")}, {QStringLiteral("demo"), true}};
            const QJsonObject event = events::eventToJson({QUuid::createUuid(), QStringLiteral("twitch.reward_redeemed"),
                                                           QString(), QDateTime::currentDateTimeUtc(), QString(), d});
            window.send(actionsRequestMessage({requestId, QString::fromLatin1(msg::kTestEvent), {{QStringLiteral("event"), event}}}));
        };
        const auto update = [](Window &window, qint64 requestId, std::optional<ReglerMode> mode, std::optional<int> cycle) {
            SettingsUpdate u;
            u.requestId = requestId;
            u.colorMode = mode;
            u.colorCycleMinutes = cycle;
            window.send(settingsUpdateMessage(u));
        };
        // value liegt zwischen lo und hi (Grad, ohne Umlauf über 0 in diesem Test)
        const auto between = [](double value, double lo, double hi) {
            return value >= lo - 0.01 && value <= hi + 0.01;
        };
        QElapsedTimer clock;
        clock.start();
        double savedAnchor = 0;

        {
            Core core(data.path(), socketPath, configHome, args);
            Window window;
            QVERIFY(QTest::qWaitFor([&] { return window.open(socketPath); }, kWait));
            QTRY_VERIFY_WITH_TIMEOUT(window.vote().has_value(), kWait);
            QCOMPARE(window.vote()->mode, ReglerMode::Points);
            QCOMPARE(window.vote()->cycleMs, 5 * 60000); // Standard runde_min 5
            QVERIFY(!window.vote()->anchorHue.has_value());
            QVERIFY(!window.vote()->rewardsPaused);

            // Rot: erstes Ziel 25 Grad (Übergang vom festen Farbton abwarten, P17b-3); Grün mit mehr
            // Punkten: Übergang 25 → 145
            redeem(window, 1, VoteColor::Red, 250);
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->hue.value_or(-1), 25.0, kWait);
            QTest::qWait(int(dss::kHueTransitionMs) + 100);
            const qint64 posted = clock.elapsed();
            redeem(window, 2, VoteColor::Green, 500);
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->hue.value_or(-1), 145.0, kWait);
            const qint64 seen = clock.elapsed();
            const ColorVoteInfo green = *window.vote();
            QCOMPARE(green.fromHue, 25.0);

            // Mitten im Übergang auf «Automatisch», Runde 1 min: Anker beim gezeigten Farbton
            QTest::qWait(1000);
            const qint64 sent = clock.elapsed();
            update(window, 3, ReglerMode::Auto, 1);
            QTRY_VERIFY_WITH_TIMEOUT(window.result(3).has_value(), kWait);
            QVERIFY2(window.result(3)->ok, qPrintable(window.result(3)->message));
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->mode, ReglerMode::Auto, kWait);
            const qint64 seenAuto = clock.elapsed();
            ColorVoteInfo autoVote = *window.vote();
            QCOMPARE(autoVote.cycleMs, 60000);
            QVERIFY(autoVote.anchorHue.has_value());
            const double lo = transitionHue(25, 145, green.elapsedMs + (sent - seen));
            const double hi = transitionHue(25, 145, green.elapsedMs + (seenAuto - posted));
            QVERIFY2(lo > 26 && between(*autoVote.anchorHue, lo, hi),
                     qPrintable(QStringLiteral("%1 nicht in %2 bis %3").arg(*autoVote.anchorHue).arg(lo).arg(hi)));
            QVERIFY(autoVote.clockMs > 0);

            // Einlösung im Durchlauf: zählt, wirkt aber nicht (gleicher Anker)
            redeem(window, 4, VoteColor::Blue, 2000);
            QTRY_COMPARE_WITH_TIMEOUT(window.points("blue"), 2000, kWait);
            QCOMPARE(window.vote()->mode, ReglerMode::Auto);
            QCOMPARE(window.vote()->anchorHue, autoVote.anchorHue);
            QVERIFY(core.waitForLog(QStringLiteral("Probelauf-Einlösung gezählt, blue")));

            // Neue Runde 2 min: neuer Anker beim gezeigten Farbton (6 Grad je Sekunde)
            const qint64 sentCycle = clock.elapsed();
            update(window, 5, std::nullopt, 2);
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->cycleMs, 120000, kWait);
            const qint64 seenCycle = clock.elapsed();
            const ColorVoteInfo cycleVote = *window.vote();
            QCOMPARE(cycleVote.mode, ReglerMode::Auto);
            const double cycleLo = reglerHue(*autoVote.anchorHue, autoVote.anchorElapsedMs + (sentCycle - seenAuto), 60000);
            const double cycleHi = reglerHue(*autoVote.anchorHue, autoVote.anchorElapsedMs + (seenCycle - sent), 60000);
            QVERIFY2(between(*cycleVote.anchorHue, cycleLo, cycleHi),
                     qPrintable(QStringLiteral("%1 nicht in %2 bis %3").arg(*cycleVote.anchorHue).arg(cycleLo).arg(cycleHi)));

            // dss-cli farbwahl zeigt Modus und Runde
            testhelp::CliResult cli = testhelp::runCliOnly({QStringLiteral("farbwahl"), QStringLiteral("--verbindung"), socketPath});
            QCOMPARE(cli.exitCode, 0);
            QVERIFY2(cli.out.contains(QStringLiteral("Modus: automatisch, Runde: 2 min, Farbton jetzt ")), qPrintable(cli.out));

            // Zurück auf «Kanalpunkte» (dss-cli): Übergang vom gezeigten Farbton zum Ziel Blau (255)
            const qint64 sentBack = clock.elapsed();
            cli = testhelp::runCliOnly({QStringLiteral("farbwahl-modus"), QStringLiteral("kanalpunkte"),
                                        QStringLiteral("--verbindung"), socketPath});
            QVERIFY2(cli.exitCode == 0, qPrintable(cli.err));
            QVERIFY2(cli.out.contains(QStringLiteral("Modus: kanalpunkte, Runde: 2 min")), qPrintable(cli.out));
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->mode, ReglerMode::Points, kWait);
            const qint64 seenBack = clock.elapsed();
            const ColorVoteInfo back = *window.vote();
            QCOMPARE(back.hue.value_or(-1), 255.0);
            QVERIFY(!back.anchorHue.has_value());
            const double backLo = reglerHue(*cycleVote.anchorHue, cycleVote.anchorElapsedMs + (sentBack - seenCycle), 120000);
            const double backHi = reglerHue(*cycleVote.anchorHue, cycleVote.anchorElapsedMs + (seenBack - sentCycle), 120000);
            QVERIFY2(between(back.fromHue, backLo, backHi),
                     qPrintable(QStringLiteral("%1 nicht in %2 bis %3").arg(back.fromHue).arg(backLo).arg(backHi)));
            QVERIFY(back.elapsedMs < dss::kHueTransitionMs);

            // Durchlauf, Stand leeren, zurück: P17b-3: niemand hat gewählt, also Übergang vom gezeigten
            // zum festen Farbton (195), ohne Ziel
            update(window, 6, ReglerMode::Auto, std::nullopt);
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->mode, ReglerMode::Auto, kWait);
            window.send(colorVoteRequestMessage(msg::kColorVoteReset, 7));
            QTRY_VERIFY_WITH_TIMEOUT(window.result(7).has_value() && !window.vote()->hue.has_value(), kWait);
            QCOMPARE(window.vote()->mode, ReglerMode::Auto);
            update(window, 8, ReglerMode::Points, std::nullopt);
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->mode, ReglerMode::Points, kWait);
            QVERIFY(!window.vote()->hue.has_value());
            QCOMPARE(window.vote()->fixedHue, 195.0);
            QVERIFY(window.vote()->fixedElapsedMs < dss::kHueTransitionMs);
            QVERIFY2(core.log().contains(QStringLiteral("nach 195.0 Grad")), qPrintable(core.log()));

            // Übergang abwarten, wieder «Automatisch» (Anker beim festen Farbton), dann Neustart
            QTest::qWait(int(dss::kHueTransitionMs) + 100);
            update(window, 9, ReglerMode::Auto, std::nullopt);
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->mode, ReglerMode::Auto, kWait);
            savedAnchor = *window.vote()->anchorHue;
            QVERIFY2(qAbs(savedAnchor - 195) < 1e-9, qPrintable(QString::number(savedAnchor, 'g', 17)));

            // Falsche Aufrufe
            cli = testhelp::runCliOnly({QStringLiteral("farbwahl-modus"), QStringLiteral("automatisch"), QStringLiteral("--runde"),
                                        QStringLiteral("11"), QStringLiteral("--verbindung"), socketPath});
            QCOMPARE(cli.exitCode, 2);
            cli = testhelp::runCliOnly({QStringLiteral("farbwahl-modus"), QStringLiteral("bunt"), QStringLiteral("--verbindung"), socketPath});
            QCOMPARE(cli.exitCode, 2);
            cli = testhelp::runCliOnly({QStringLiteral("farbwahl"), QStringLiteral("--runde"), QStringLiteral("3"),
                                        QStringLiteral("--verbindung"), socketPath});
            QCOMPARE(cli.exitCode, 2);
            window.close();
            QVERIFY2(core.stop(), qPrintable(core.log()));
        }

        // kern.ini hat Modus und Runde; farbwahl.json kein Ziel (zurückgesetzt, niemand hat gewählt)
        const QByteArray ini = readFile(configHome + QStringLiteral("/dons-streaming-studio-entwicklung/kern.ini"));
        QVERIFY2(ini.contains("modus=automatisch\nrunde_min=2\n"), ini.constData());
        ColorVoteData saved;
        QString error;
        QVERIFY2(parseColorVote(readFile(voteFile), &saved, &error), qPrintable(error));
        QVERIFY(!saved.hue.has_value());
        saved.hue = savedAnchor;

        // Neustart im Modus «Automatisch»: Durchlauf beginnt ohne gespeichertes Ziel beim festen Farbton
        {
            Core core(data.path(), socketPath, configHome, args);
            Window window;
            QVERIFY(QTest::qWaitFor([&] { return window.open(socketPath); }, kWait));
            QTRY_VERIFY_WITH_TIMEOUT(window.vote().has_value(), kWait);
            QCOMPARE(window.vote()->mode, ReglerMode::Auto);
            QCOMPARE(window.vote()->cycleMs, 120000);
            QVERIFY(window.vote()->anchorHue.has_value());
            QVERIFY2(qAbs(*window.vote()->anchorHue - *saved.hue) < 1e-9, qPrintable(QString::number(*window.vote()->anchorHue)));
            window.close();
            QVERIFY2(core.stop(), qPrintable(core.log()));
        }

        // Ohne Kern: Exit-Code 4
        const testhelp::CliResult cli = testhelp::runCliOnly({QStringLiteral("farbwahl-modus"), QStringLiteral("automatisch"),
                                                              QStringLiteral("--verbindung"), socketPath});
        QCOMPARE(cli.exitCode, 4);
    }

    // P17b-1: Modus «Fest». Wechsel nach «Fest» und neuer Farbton mit Übergang vom gezeigten Farbton,
    // Einlösungen zählen, wirken aber nicht, zurück auf «Kanalpunkte» mit Übergang zum Ziel, «Fest» →
    // «Automatisch» mit Anker beim festen Farbton, Neustart im Modus «Fest» ohne Übergang; dss-cli
    // farbwahl-modus fest --farbton und farbwahl. Einlösungen als Probelauf über test_event.
    void fixedHue()
    {
        QTemporaryDir data;
        const auto runtime = testhelp::runtimeDir();
        QVERIFY(data.isValid() && runtime->isValid());
        const QString socketPath = runtime->filePath(QStringLiteral("kern.sock"));
        const QString configHome = testhelp::testConfigHome();
        const QStringList args{QStringLiteral("--vorfuehrung"), QStringLiteral("--testereignisse")};
        const auto redeem = [](Window &window, qint64 requestId, VoteColor color, int cost) {
            const QJsonObject d{{QStringLiteral("redemption_id"), QStringLiteral("f-%1").arg(requestId)},
                                {QStringLiteral("user_id"), QStringLiteral("1")},
                                {QStringLiteral("user_login"), QStringLiteral("zuschauer")},
                                {QStringLiteral("user_name"), QStringLiteral("Zuschauer")},
                                {QStringLiteral("user_input"), QString()}, {QStringLiteral("reward_id"), demoRewardId(color)},
                                {QStringLiteral("reward_title"), QStringLiteral("Farbe")}, {QStringLiteral("reward_cost"), cost},
                                {QStringLiteral("status"), QStringLiteral("unfulfilled")}, {QStringLiteral("demo"), true}};
            const QJsonObject event = events::eventToJson({QUuid::createUuid(), QStringLiteral("twitch.reward_redeemed"),
                                                           QString(), QDateTime::currentDateTimeUtc(), QString(), d});
            window.send(actionsRequestMessage({requestId, QString::fromLatin1(msg::kTestEvent), {{QStringLiteral("event"), event}}}));
        };
        const auto update = [](Window &window, qint64 requestId, std::optional<ReglerMode> mode, std::optional<double> hue) {
            SettingsUpdate u;
            u.requestId = requestId;
            u.colorMode = mode;
            u.colorFixedHue = hue;
            window.send(settingsUpdateMessage(u));
        };
        // value liegt zwischen lo und hi (Grad, ohne Umlauf über 0 in diesem Test)
        const auto between = [](double value, double lo, double hi) {
            return value >= lo - 0.01 && value <= hi + 0.01;
        };

        {
            Core core(data.path(), socketPath, configHome, args);
            Window window;
            QVERIFY(QTest::qWaitFor([&] { return window.open(socketPath); }, kWait));
            QTRY_VERIFY_WITH_TIMEOUT(window.vote().has_value(), kWait);
            QCOMPARE(window.vote()->mode, ReglerMode::Points);
            // P17b-3: der feste Farbton gilt bei «Kanalpunkte» ohne Stimme (Standard 195); ein neuer
            // läuft in 4 s dorthin
            QCOMPARE(window.vote()->fixedHue, 195.0);
            QCOMPARE(window.vote()->fixedElapsedMs, dss::kHueTransitionMs);
            update(window, 10, std::nullopt, 60);
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->fixedHue, 60.0, kWait);
            QCOMPARE(window.vote()->fixedFromHue, 195.0);
            QVERIFY(window.vote()->fixedElapsedMs < dss::kHueTransitionMs);
            QVERIFY2(core.log().contains(QStringLiteral("Farbwahl: fest, von 195.0 nach 60.0 Grad")), qPrintable(core.log()));

            // Rot: erstes Ziel 25 Grad, Übergang vom gezeigten festen Farbton (60 bis 195) dorthin
            redeem(window, 1, VoteColor::Red, 250);
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->hue.value_or(-1), 25.0, kWait);
            QVERIFY2(between(window.vote()->fromHue, 60, 195), qPrintable(QString::number(window.vote()->fromHue)));
            QVERIFY(window.vote()->elapsedMs < dss::kHueTransitionMs);
            QTest::qWait(int(dss::kHueTransitionMs) + 100);

            // «Fest» auf 100: Übergang 25 → 100
            update(window, 2, ReglerMode::Fixed, 100);
            QTRY_VERIFY_WITH_TIMEOUT(window.result(2).has_value(), kWait);
            QVERIFY2(window.result(2)->ok, qPrintable(window.result(2)->message));
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->mode, ReglerMode::Fixed, kWait);
            ColorVoteInfo fixed = *window.vote();
            QCOMPARE(fixed.fixedHue, 100.0);
            QCOMPARE(fixed.fixedFromHue, 25.0);
            QVERIFY(fixed.fixedElapsedMs < dss::kHueTransitionMs);
            QVERIFY(!fixed.anchorHue.has_value());
            QVERIFY2(core.log().contains(QStringLiteral("Farbwahl: fest, von 25.0 nach 100.0 Grad")), qPrintable(core.log()));

            // Einlösung im Modus «Fest»: zählt, wirkt aber nicht
            redeem(window, 3, VoteColor::Green, 500);
            QTRY_COMPARE_WITH_TIMEOUT(window.points("green"), 500, kWait);
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->hue.value_or(-1), 145.0, kWait);
            QCOMPARE(window.vote()->mode, ReglerMode::Fixed);
            QCOMPARE(window.vote()->fixedHue, 100.0);

            // Neuer Farbton über dss-cli: Übergang vom gezeigten Farbton (25 bis 100) nach 200
            testhelp::CliResult cli = testhelp::runCliOnly({QStringLiteral("farbwahl-modus"), QStringLiteral("fest"),
                                                            QStringLiteral("--farbton"), QStringLiteral("200"),
                                                            QStringLiteral("--verbindung"), socketPath});
            QVERIFY2(cli.exitCode == 0, qPrintable(cli.err));
            QVERIFY2(cli.out.contains(QStringLiteral("Modus: fest, Runde: 5 min, Farbton: 200.0 Grad")), qPrintable(cli.out));
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->fixedHue, 200.0, kWait);
            fixed = *window.vote();
            QVERIFY2(between(fixed.fixedFromHue, 25, 100), qPrintable(QString::number(fixed.fixedFromHue)));
            QVERIFY(fixed.fixedElapsedMs < dss::kHueTransitionMs);
            cli = testhelp::runCliOnly({QStringLiteral("farbwahl"), QStringLiteral("--verbindung"), socketPath});
            QCOMPARE(cli.exitCode, 0);
            QVERIFY2(cli.out.contains(QStringLiteral("Modus: fest, Runde: 5 min, Farbton 200.0 Grad")), qPrintable(cli.out));

            // Zurück auf «Kanalpunkte»: Übergang vom gezeigten Farbton (zwischen Start und 200) zum Ziel Grün
            update(window, 4, ReglerMode::Points, std::nullopt);
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->mode, ReglerMode::Points, kWait);
            const ColorVoteInfo back = *window.vote();
            QCOMPARE(back.hue.value_or(-1), 145.0);
            QCOMPARE(back.fixedHue, 200.0); // P17b-3: bleibt mitgeschickt, wirkt mit Stimme nicht
            QVERIFY2(between(back.fromHue, fixed.fixedFromHue, 200), qPrintable(QString::number(back.fromHue)));
            QVERIFY(back.elapsedMs < dss::kHueTransitionMs);

            // Wieder «Fest» (Farbton bleibt 200), Übergang abwarten, dann «Automatisch»: Anker bei 200
            update(window, 5, ReglerMode::Fixed, std::nullopt);
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->mode, ReglerMode::Fixed, kWait);
            QCOMPARE(window.vote()->fixedHue, 200.0);
            QTest::qWait(int(dss::kHueTransitionMs) + 100);
            update(window, 6, ReglerMode::Auto, std::nullopt);
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->mode, ReglerMode::Auto, kWait);
            QVERIFY2(qAbs(window.vote()->anchorHue.value_or(-1) - 200) < 1e-9,
                     qPrintable(QString::number(window.vote()->anchorHue.value_or(-1), 'g', 17)));
            QCOMPARE(window.vote()->fixedHue, 200.0);

            // Falsche Aufrufe
            for (const QStringList &wrong :
                 {QStringList{QStringLiteral("farbwahl-modus"), QStringLiteral("fest"), QStringLiteral("--farbton"), QStringLiteral("360")},
                  QStringList{QStringLiteral("farbwahl-modus"), QStringLiteral("fest"), QStringLiteral("--farbton"), QStringLiteral("12.25")},
                  QStringList{QStringLiteral("farbwahl-modus"), QStringLiteral("fest"), QStringLiteral("--farbton"), QStringLiteral("rot")},
                  QStringList{QStringLiteral("farbwahl-modus"), QStringLiteral("automatisch"), QStringLiteral("--farbton"), QStringLiteral("10")},
                  QStringList{QStringLiteral("farbwahl"), QStringLiteral("--farbton"), QStringLiteral("10")}}) {
                cli = testhelp::runCliOnly(wrong + QStringList{QStringLiteral("--verbindung"), socketPath});
                QVERIFY2(cli.exitCode == 2, qPrintable(wrong.join(QLatin1Char(' '))));
            }
            QCOMPARE(window.vote()->mode, ReglerMode::Auto);

            // Mit Komma, dann Neustart im Modus «Fest»
            cli = testhelp::runCliOnly({QStringLiteral("farbwahl-modus"), QStringLiteral("fest"), QStringLiteral("--farbton"),
                                        QStringLiteral("287,5"), QStringLiteral("--verbindung"), socketPath});
            QVERIFY2(cli.exitCode == 0, qPrintable(cli.err));
            QTRY_COMPARE_WITH_TIMEOUT(window.vote()->fixedHue, 287.5, kWait);
            window.close();
            QVERIFY2(core.stop(), qPrintable(core.log()));
        }
        const QByteArray ini = readFile(configHome + QStringLiteral("/dons-streaming-studio-entwicklung/kern.ini"));
        QVERIFY2(ini.contains("modus=fest\nrunde_min=5\nfarbton=287.5\n"), ini.constData());

        // Neustart im Modus «Fest»: gleich beim festen Farbton, ohne Übergang
        {
            Core core(data.path(), socketPath, configHome, args);
            Window window;
            QVERIFY(QTest::qWaitFor([&] { return window.open(socketPath); }, kWait));
            QTRY_VERIFY_WITH_TIMEOUT(window.vote().has_value(), kWait);
            QCOMPARE(window.vote()->mode, ReglerMode::Fixed);
            QCOMPARE(window.vote()->fixedHue, 287.5);
            QCOMPARE(window.vote()->fixedFromHue, 287.5);
            QCOMPARE(window.vote()->fixedElapsedMs, dss::kHueTransitionMs);
            QVERIFY2(core.log().contains(QStringLiteral("Farbwahl: fest auf 287.5 Grad")), qPrintable(core.log()));
            window.close();
            QVERIFY2(core.stop(), qPrintable(core.log()));
        }
    }
};

QTEST_GUILESS_MAIN(TestCoreColorVote)
#include "tst_kernfarbwahl.moc"
