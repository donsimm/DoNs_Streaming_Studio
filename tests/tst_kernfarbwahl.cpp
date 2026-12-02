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
// - P16 B9: Probelauf (--vorfuehrung, Marke demo, dss-cli probelauf-farbe) zählt, erledigt nie.
// Eigener Datenordner, eigener Ordner der Einstellungen; das Token legt systemd-creds --user ab (wie
// tst_kerntwitch).

#include "actionprotocol.h"
#include "colorvote.h"
#include "event.h"
#include "prozesshilfe.h"
#include "protocol.h"
#include "twitchtestserver.h"
#include "version.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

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
            QTRY_COMPARE_WITH_TIMEOUT(server.fulfilled, QStringList{QStringLiteral("einloesung-rot-1")}, kWait);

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
};

QTEST_GUILESS_MAIN(TestCoreColorVote)
#include "tst_kernfarbwahl.moc"
