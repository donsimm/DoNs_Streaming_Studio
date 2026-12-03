// Prüft die Einstellungen des Kerns (P10-vor, Teil A 3) ohne Qt Gui: Standardwerte je Version,
// Prüfung der Werte, Lesen und Schreiben von kern.ini, atomares Schreiben und die Adresse im
// Heimnetz aus der Standardroute. Testdaten: tests/daten/proc/heimnetz/net/route ist eine Kopie
// von /proc/net/route des Studio-PCs vom 2026-11-03 20:52:31 (enp3s0, 192.0.2.9);
// messung1 (enx020000000001) und ohne-route wie in tst_systemstats (CLAUDE.md Regel 7).

#include "coresettings.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <sys/stat.h>

using namespace dss;

namespace {

const QString kData = QStringLiteral(DSS_TEST_PROC_DIR);

QByteArray readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

bool writeFile(const QString &path, const QByteArray &data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

ino_t inode(const QString &path)
{
    struct stat st{};
    return ::stat(QFile::encodeName(path).constData(), &st) == 0 ? st.st_ino : 0;
}

// Adressen wie auf dem Studio-PC am 2026-11-03 (ip -4 addr, ip -6 addr): enp3s0 mit IPv6
// link-local und 192.0.2.9; lo mit 127.0.0.1.
QList<QHostAddress> studioAddresses(const QString &iface)
{
    if (iface == QStringLiteral("enp3s0"))
        return {QHostAddress(QStringLiteral("fe80::1")), QHostAddress(QStringLiteral("192.0.2.9"))};
    if (iface == QStringLiteral("enx020000000001"))
        return {QHostAddress(QStringLiteral("169.254.3.4")), QHostAddress(QStringLiteral("172.20.10.2"))};
    if (iface == QStringLiteral("lo"))
        return {QHostAddress(QStringLiteral("127.0.0.1"))};
    return {};
}

// Zählt die Aufrufe, damit geprüft ist, dass die Adresse nur einmal ermittelt wird.
struct FakeDetector
{
    QString address;
    QString reason = QStringLiteral("keine Standardroute mit IPv4");
    int *calls;

    QString operator()(QString *iface, QString *why) const
    {
        ++*calls;
        if (iface)
            *iface = QStringLiteral("enp3s0");
        if (address.isEmpty() && why)
            *why = reason;
        return address;
    }
};

} // namespace

class TestCoreSettings : public QObject
{
    Q_OBJECT

private slots:
    void defaultsPerEdition()
    {
        QCOMPARE(defaultCoreSettings(Edition::Installed).port, 8080);
        QCOMPARE(defaultCoreSettings(Edition::Development).port, 8081);
        QVERIFY(defaultCoreSettings(Edition::Installed).homeAddress.isEmpty());
        QVERIFY(coreSettingsPath(Edition::Installed).endsWith(QStringLiteral("/dons-streaming-studio/kern.ini")));
        QVERIFY(coreSettingsPath(Edition::Development)
                    .endsWith(QStringLiteral("/dons-streaming-studio-entwicklung/kern.ini")));
    }

    void port_data()
    {
        QTest::addColumn<int>("port");
        QTest::addColumn<bool>("valid");
        QTest::newRow("0") << 0 << false;
        QTest::newRow("80") << 80 << false;
        QTest::newRow("1023") << 1023 << false;
        QTest::newRow("1024") << 1024 << true;
        QTest::newRow("8080") << 8080 << true;
        QTest::newRow("32767") << 32767 << true;
        QTest::newRow("32768") << 32768 << false;
        QTest::newRow("65535") << 65535 << false;
        QTest::newRow("-1") << -1 << false;
    }

    void port()
    {
        QFETCH(int, port);
        QFETCH(bool, valid);
        QCOMPARE(validatePort(port).isEmpty(), valid);
    }

    void address_data()
    {
        QTest::addColumn<QString>("address");
        QTest::addColumn<bool>("valid");
        QTest::newRow("leer") << QString() << true;
        QTest::newRow("192.0.2.9") << QStringLiteral("192.0.2.9") << true;
        QTest::newRow("10.0.0.1") << QStringLiteral("10.0.0.1") << true;
        QTest::newRow("172.20.10.2") << QStringLiteral("172.20.10.2") << true;
        QTest::newRow("223.255.255.255") << QStringLiteral("223.255.255.255") << true;
        QTest::newRow("0.0.0.0") << QStringLiteral("0.0.0.0") << false;
        QTest::newRow("127.0.0.1") << QStringLiteral("127.0.0.1") << false;
        QTest::newRow("224.0.0.1") << QStringLiteral("224.0.0.1") << false;
        QTest::newRow("255.255.255.255") << QStringLiteral("255.255.255.255") << false;
        QTest::newRow("256") << QStringLiteral("192.0.2.256") << false;
        QTest::newRow("führende Null") << QStringLiteral("192.0.02.9") << false;
        QTest::newRow("drei Teile") << QStringLiteral("192.0.2") << false;
        QTest::newRow("eine Zahl") << QStringLiteral("1") << false;
        QTest::newRow("IPv6") << QStringLiteral("fe80::1") << false;
        QTest::newRow("Name") << QStringLiteral("studio.local") << false;
        QTest::newRow("Leerzeichen") << QStringLiteral(" 192.0.2.9") << false;
    }

    void address()
    {
        QFETCH(QString, address);
        QFETCH(bool, valid);
        QCOMPARE(validateHomeAddress(address).isEmpty(), valid);
    }

    void parseValid()
    {
        const CoreSettings defaults{8081, QString()};
        CoreSettings s;
        QString error;
        QVERIFY2(parseCoreSettings(serializeCoreSettings({9000, QStringLiteral("192.0.2.9")}), defaults, &s,
                                   &error),
                 qPrintable(error));
        QCOMPARE(s, (CoreSettings{9000, QStringLiteral("192.0.2.9")}));
        // Fehlende Angaben gelten mit dem Standardwert, Kommentare und Leerzeichen erlaubt.
        QVERIFY(parseCoreSettings("# nur ein Kommentar\n\n[overlay-server]\n  port = 8090 \n", defaults, &s,
                                  &error));
        QCOMPARE(s, (CoreSettings{8090, QString()}));
        QVERIFY(parseCoreSettings("", defaults, &s, &error));
        QCOMPARE(s, defaults);
        QVERIFY(parseCoreSettings("[overlay-server]\nadresse-im-heimnetz=\n", defaults, &s, &error));
        QCOMPARE(s, defaults);
    }

    // P10c: Abschnitt [obs]. Ohne Abschnitt bleibt OBS aus (Dateien von vor P10c).
    void parseObs()
    {
        const CoreSettings defaults{8081, QString()};
        CoreSettings s;
        QString error;
        QVERIFY(parseCoreSettings("[overlay-server]\nport=8090\n", defaults, &s, &error));
        QCOMPARE(s.obsEnabled, false);
        QCOMPARE(s.obsHost, QString());
        QCOMPARE(s.obsPort, 4455);
        // «port» gibt es in beiden Abschnitten; doppelt gilt je Abschnitt.
        QVERIFY2(parseCoreSettings("[overlay-server]\nport=8090\n[obs]\naktiv=ja\nadresse=192.0.2.116\nport=4456\n",
                                   defaults, &s, &error),
                 qPrintable(error));
        QCOMPARE(s.port, 8090);
        QCOMPARE(s.obsEnabled, true);
        QCOMPARE(s.obsHost, QStringLiteral("192.0.2.116"));
        QCOMPARE(s.obsPort, 4456);
        // Hin und zurück, auch mit Rechnername und 127.x (Tests, OBS auf demselben PC)
        for (const QString &host : {QStringLiteral("127.0.0.1"), QStringLiteral("streaming-pc.local")}) {
            CoreSettings written{8090, QString()};
            written.obsEnabled = true;
            written.obsHost = host;
            written.obsPort = 65535;
            QVERIFY2(parseCoreSettings(serializeCoreSettings(written), defaults, &s, &error), qPrintable(error));
            QCOMPARE(s, written);
        }
        // Passwort steht nie in der Datei: keine solche Angabe
        QVERIFY(!serializeCoreSettings({8090, QString()}).contains("passwort="));
        QVERIFY(!parseCoreSettings("[obs]\npasswort=x\n", defaults, &s, &error));
    }

    void parseObsInvalid_data()
    {
        QTest::addColumn<QByteArray>("text");
        QTest::addColumn<QString>("message");
        QTest::newRow("aktiv") << QByteArray("[obs]\naktiv=vielleicht\n") << QStringLiteral("ja oder nein");
        QTest::newRow("aktiv ohne Adresse") << QByteArray("[obs]\naktiv=ja\n") << QStringLiteral("braucht die Adresse");
        QTest::newRow("Adresse") << QByteArray("[obs]\nadresse=a b\n") << QStringLiteral("Adresse von OBS «a b»");
        QTest::newRow("Adresse mit Schema") << QByteArray("[obs]\nadresse=ws://x\n") << QStringLiteral("ungültig");
        QTest::newRow("Port 0") << QByteArray("[obs]\nport=0\n") << QStringLiteral("Port von OBS 0");
        QTest::newRow("Port zu gross") << QByteArray("[obs]\nport=65536\n") << QStringLiteral("Port von OBS 65536");
        QTest::newRow("Port Text") << QByteArray("[obs]\nport=acht\n") << QStringLiteral("keine ganze Zahl");
        QTest::newRow("doppelt") << QByteArray("[obs]\nport=1\nport=2\n") << QStringLiteral("«port» doppelt");
        QTest::newRow("unbekannt") << QByteArray("[obs]\nhost=x\n") << QStringLiteral("unbekannte Angabe «host»");
    }

    void parseObsInvalid()
    {
        QFETCH(QByteArray, text);
        QFETCH(QString, message);
        CoreSettings s;
        QString error;
        QVERIFY(!parseCoreSettings(text, {8081, QString()}, &s, &error));
        QVERIFY2(error.contains(message), qPrintable(error));
    }

    void changeObs()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("kern.ini"));
        int calls = 0;
        CoreSettingsStore store(path, {8081, QString()}, FakeDetector{QString(), QStringLiteral("keine Route"), &calls});
        QStringList log;
        QStringList warnings;
        store.load(&log, &warnings);
        QString error;
        // Einschalten braucht eine Adresse; checkChange ändert nichts
        CoreSettingsChange change;
        change.obsEnabled = true;
        QVERIFY(store.checkChange(change).contains(QStringLiteral("braucht die Adresse")));
        QVERIFY(!store.change(change, &error));
        QCOMPARE(store.settings().obsEnabled, false);
        change.obsHost = QStringLiteral("192.0.2.116");
        QVERIFY(store.checkChange(change).isEmpty());
        QCOMPARE(store.settings().obsEnabled, false);
        QVERIFY2(store.change(change, &error), qPrintable(error));
        QCOMPARE(store.settings().obsHost, QStringLiteral("192.0.2.116"));
        QVERIFY(readFile(path).contains("aktiv=ja\nadresse=192.0.2.116\nport=4455\n"));
        // Adresse leeren geht nur, wenn die Verbindung gleichzeitig aus ist
        CoreSettingsChange clear;
        clear.obsHost = QString();
        QVERIFY(!store.change(clear, &error));
        clear.obsEnabled = false;
        QVERIFY2(store.change(clear, &error), qPrintable(error));
        QVERIFY(store.checkChange(CoreSettingsChange{}).contains(QStringLiteral("Keine Einstellung")));
        CoreSettingsChange port;
        port.obsPort = 70000;
        QVERIFY(!store.change(port, &error));
        QVERIFY2(error.contains(QStringLiteral("Port von OBS 70000")), qPrintable(error));
    }

    // P13: Abschnitt [twitch]. Ohne Abschnitt bleibt Twitch aus (Dateien von vor P13).
    void parseTwitch()
    {
        const CoreSettings defaults{8081, QString()};
        CoreSettings s;
        QString error;
        QVERIFY(parseCoreSettings("[overlay-server]\nport=8090\n", defaults, &s, &error));
        QCOMPARE(s.twitchEnabled, false);
        QCOMPARE(s.twitchClientId, QString());
        // «aktiv» gibt es in [obs] und [twitch]; doppelt gilt je Abschnitt.
        QVERIFY2(parseCoreSettings("[obs]\naktiv=nein\n[twitch]\naktiv=ja\nclient-id=abc123XYZ\n", defaults, &s, &error),
                 qPrintable(error));
        QCOMPARE(s.obsEnabled, false);
        QCOMPARE(s.twitchEnabled, true);
        QCOMPARE(s.twitchClientId, QStringLiteral("abc123XYZ"));
        // Hin und zurück
        CoreSettings written{8090, QString()};
        written.twitchEnabled = true;
        written.twitchClientId = QStringLiteral("testclient0123456789");
        const QByteArray text = serializeCoreSettings(written);
        QVERIFY(text.contains("[twitch]\naktiv=ja\nclient-id=testclient0123456789\n"));
        QVERIFY2(parseCoreSettings(text, defaults, &s, &error), qPrintable(error));
        QCOMPARE(s, written);
        // Token und Secret stehen nie in der Datei: keine solche Angabe
        QVERIFY(!parseCoreSettings("[twitch]\nclient-secret=x\n", defaults, &s, &error));
        QVERIFY(!parseCoreSettings("[twitch]\ntoken=x\n", defaults, &s, &error));
    }

    void parseTwitchInvalid_data()
    {
        QTest::addColumn<QByteArray>("text");
        QTest::addColumn<QString>("message");
        QTest::newRow("aktiv") << QByteArray("[twitch]\naktiv=1\n") << QStringLiteral("ja oder nein");
        QTest::newRow("aktiv ohne Client-ID") << QByteArray("[twitch]\naktiv=ja\n") << QStringLiteral("braucht die Client-ID");
        QTest::newRow("Client-ID Zeichen") << QByteArray("[twitch]\nclient-id=ab-cd\n") << QStringLiteral("Client-ID von Twitch ungültig");
        QTest::newRow("Client-ID lang") << QByteArray("[twitch]\nclient-id=" + QByteArray(65, 'a') + "\n")
                                        << QStringLiteral("höchstens 64");
        QTest::newRow("doppelt") << QByteArray("[twitch]\naktiv=nein\naktiv=nein\n") << QStringLiteral("«aktiv» doppelt");
        QTest::newRow("unbekannt") << QByteArray("[twitch]\nkanal=x\n") << QStringLiteral("unbekannte Angabe «kanal»");
    }

    void parseTwitchInvalid()
    {
        QFETCH(QByteArray, text);
        QFETCH(QString, message);
        CoreSettings s;
        QString error;
        QVERIFY(!parseCoreSettings(text, {8081, QString()}, &s, &error));
        QVERIFY2(error.contains(message), qPrintable(error));
    }

    void changeTwitch()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("kern.ini"));
        int calls = 0;
        CoreSettingsStore store(path, {8081, QString()}, FakeDetector{QString(), QStringLiteral("keine Route"), &calls});
        QStringList log;
        QStringList warnings;
        store.load(&log, &warnings);
        QString error;
        // Einschalten braucht eine Client-ID
        CoreSettingsChange change;
        change.twitchEnabled = true;
        QVERIFY(store.checkChange(change).contains(QStringLiteral("braucht die Client-ID")));
        QVERIFY(!store.change(change, &error));
        QCOMPARE(store.settings().twitchEnabled, false);
        change.twitchClientId = QStringLiteral("testclient");
        QVERIFY2(store.change(change, &error), qPrintable(error));
        QCOMPARE(store.settings().twitchEnabled, true);
        QVERIFY(readFile(path).contains("[twitch]\naktiv=ja\nclient-id=testclient\n"));
        // Client-ID leeren geht nur, wenn Twitch gleichzeitig aus ist
        CoreSettingsChange clear;
        clear.twitchClientId = QString();
        QVERIFY(!store.change(clear, &error));
        clear.twitchEnabled = false;
        QVERIFY2(store.change(clear, &error), qPrintable(error));
        CoreSettingsChange wrong;
        wrong.twitchClientId = QStringLiteral("a b");
        QVERIFY(!store.change(wrong, &error));
        QVERIFY2(error.contains(QStringLiteral("Client-ID von Twitch ungültig")), qPrintable(error));
        QVERIFY(!wrong.isEmpty());
    }

    // P15 d2: Abschnitt [kamera-dienst]. Ohne Abschnitt bleibt der Dienst aus, Port 8093 (Dateien
    // von vor P15).
    void parseCamera()
    {
        const CoreSettings defaults{8081, QString()};
        CoreSettings s;
        QString error;
        QVERIFY(parseCoreSettings("[overlay-server]\nport=8090\n", defaults, &s, &error));
        QCOMPARE(s.cameraEnabled, false);
        QCOMPARE(s.cameraHost, QString());
        QCOMPARE(s.cameraPort, 8093);
        // «aktiv», «adresse» und «port» gibt es auch in [obs]; doppelt gilt je Abschnitt.
        QVERIFY2(parseCoreSettings("[obs]\naktiv=nein\nport=4455\n[kamera-dienst]\naktiv=ja\nadresse=studio-pc.local\nport=9000\n",
                                   defaults, &s, &error),
                 qPrintable(error));
        QCOMPARE(s.obsEnabled, false);
        QCOMPARE(s.cameraEnabled, true);
        QCOMPARE(s.cameraHost, QStringLiteral("studio-pc.local"));
        QCOMPARE(s.cameraPort, 9000);
        // Hin und zurück, Standard wie im Plan
        CoreSettings written{8090, QString()};
        QVERIFY(serializeCoreSettings(written).contains("[kamera-dienst]\naktiv=nein\nadresse=\nport=8093\n"));
        written.cameraEnabled = true;
        written.cameraHost = QStringLiteral("192.0.2.30");
        const QByteArray text = serializeCoreSettings(written);
        QVERIFY(text.contains("[kamera-dienst]\naktiv=ja\nadresse=192.0.2.30\nport=8093\n"));
        QVERIFY2(parseCoreSettings(text, defaults, &s, &error), qPrintable(error));
        QCOMPARE(s, written);
    }

    void parseCameraInvalid_data()
    {
        QTest::addColumn<QByteArray>("text");
        QTest::addColumn<QString>("message");
        QTest::newRow("aktiv") << QByteArray("[kamera-dienst]\naktiv=1\n") << QStringLiteral("ja oder nein");
        QTest::newRow("aktiv ohne Adresse") << QByteArray("[kamera-dienst]\naktiv=ja\n")
                                            << QStringLiteral("braucht die Adresse des Kamera-Dienstes");
        QTest::newRow("Adresse") << QByteArray("[kamera-dienst]\nadresse=http://x\n")
                                 << QStringLiteral("Adresse des Kamera-Dienstes «http://x» ungültig");
        QTest::newRow("Port Text") << QByteArray("[kamera-dienst]\nport=abc\n") << QStringLiteral("keine ganze Zahl");
        QTest::newRow("Port 0") << QByteArray("[kamera-dienst]\nport=0\n") << QStringLiteral("erlaubt sind 1 bis 65535");
        QTest::newRow("Port gross") << QByteArray("[kamera-dienst]\nport=65536\n") << QStringLiteral("erlaubt sind 1 bis 65535");
        QTest::newRow("doppelt") << QByteArray("[kamera-dienst]\nport=1\nport=2\n") << QStringLiteral("«port» doppelt");
        QTest::newRow("unbekannt") << QByteArray("[kamera-dienst]\npasswort=x\n") << QStringLiteral("unbekannte Angabe «passwort»");
    }

    void parseCameraInvalid()
    {
        QFETCH(QByteArray, text);
        QFETCH(QString, message);
        CoreSettings s;
        QString error;
        QVERIFY(!parseCoreSettings(text, {8081, QString()}, &s, &error));
        QVERIFY2(error.contains(message), qPrintable(error));
    }

    void changeCamera()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("kern.ini"));
        int calls = 0;
        CoreSettingsStore store(path, {8081, QString()}, FakeDetector{QString(), QStringLiteral("keine Route"), &calls});
        QStringList log;
        QStringList warnings;
        store.load(&log, &warnings);
        QString error;
        // Einschalten braucht eine Adresse
        CoreSettingsChange change;
        change.cameraEnabled = true;
        QVERIFY(store.checkChange(change).contains(QStringLiteral("braucht die Adresse")));
        QVERIFY(!store.change(change, &error));
        QCOMPARE(store.settings().cameraEnabled, false);
        change.cameraHost = QStringLiteral("127.0.0.1"); // nicht auf Adressen dieses PCs beschränkt
        change.cameraPort = 8094;
        QVERIFY2(store.change(change, &error), qPrintable(error));
        QCOMPARE(store.settings().cameraEnabled, true);
        QCOMPARE(store.settings().cameraPort, 8094);
        QVERIFY(readFile(path).contains("[kamera-dienst]\naktiv=ja\nadresse=127.0.0.1\nport=8094\n"));
        // Adresse leeren geht nur, wenn der Dienst gleichzeitig aus ist
        CoreSettingsChange clear;
        clear.cameraHost = QString();
        QVERIFY(!store.change(clear, &error));
        clear.cameraEnabled = false;
        QVERIFY2(store.change(clear, &error), qPrintable(error));
        CoreSettingsChange wrong;
        wrong.cameraPort = 70000;
        QVERIFY(!wrong.isEmpty());
        QVERIFY(!store.change(wrong, &error));
        QVERIFY2(error.contains(QStringLiteral("Port des Kamera-Dienstes 70000 ungültig")), qPrintable(error));
        QCOMPARE(store.settings().cameraPort, 8094);
    }

    // P16 A12: Abschnitt [youtube]. Ohne Abschnitt bleibt YouTube aus, Kontingent 10 000 (Dateien
    // von vor P16).
    void parseYouTube()
    {
        const CoreSettings defaults{8081, QString()};
        CoreSettings s;
        QString error;
        QVERIFY(parseCoreSettings("[overlay-server]\nport=8090\n", defaults, &s, &error));
        QCOMPARE(s.youtubeEnabled, false);
        QCOMPARE(s.youtubeClientId, QString());
        QCOMPARE(s.youtubeQuota, 10000);
        // «aktiv» und «client-id» gibt es auch in [twitch]; doppelt gilt je Abschnitt.
        QVERIFY2(parseCoreSettings("[twitch]\naktiv=nein\nclient-id=abc\n[youtube]\naktiv=ja\n"
                                   "client-id=123-ab_c.apps.googleusercontent.com\nkontingent=20000\n",
                                   defaults, &s, &error),
                 qPrintable(error));
        QCOMPARE(s.youtubeEnabled, true);
        QCOMPARE(s.youtubeClientId, QStringLiteral("123-ab_c.apps.googleusercontent.com"));
        QCOMPARE(s.youtubeQuota, 20000);
        // Hin und zurück, Standard wie im Plan
        CoreSettings written{8090, QString()};
        QVERIFY(serializeCoreSettings(written).contains("[youtube]\naktiv=nein\nclient-id=\nkontingent=10000\n"));
        written.youtubeEnabled = true;
        written.youtubeClientId = QStringLiteral("x.apps.googleusercontent.com");
        written.youtubeQuota = 100;
        const QByteArray text = serializeCoreSettings(written);
        QVERIFY(text.contains("[youtube]\naktiv=ja\nclient-id=x.apps.googleusercontent.com\nkontingent=100\n"));
        QVERIFY2(parseCoreSettings(text, defaults, &s, &error), qPrintable(error));
        QCOMPARE(s, written);
        // Token und Secret stehen nie in der Datei: keine solche Angabe
        QVERIFY(!parseCoreSettings("[youtube]\nclient-secret=x\n", defaults, &s, &error));
        QVERIFY(!parseCoreSettings("[youtube]\ntoken=x\n", defaults, &s, &error));
    }

    void parseYouTubeInvalid_data()
    {
        QTest::addColumn<QByteArray>("text");
        QTest::addColumn<QString>("message");
        QTest::newRow("aktiv") << QByteArray("[youtube]\naktiv=1\n") << QStringLiteral("ja oder nein");
        QTest::newRow("aktiv ohne Client-ID") << QByteArray("[youtube]\naktiv=ja\n") << QStringLiteral("braucht die Client-ID");
        QTest::newRow("Client-ID Zeichen") << QByteArray("[youtube]\nclient-id=a b\n")
                                           << QStringLiteral("Client-ID von Google ungültig");
        QTest::newRow("Client-ID lang") << QByteArray("[youtube]\nclient-id=" + QByteArray(129, 'a') + "\n")
                                        << QStringLiteral("höchstens 128");
        QTest::newRow("Kontingent Text") << QByteArray("[youtube]\nkontingent=viel\n") << QStringLiteral("keine ganze Zahl");
        QTest::newRow("Kontingent klein") << QByteArray("[youtube]\nkontingent=99\n")
                                          << QStringLiteral("erlaubt sind 100 bis 1000000");
        QTest::newRow("Kontingent gross") << QByteArray("[youtube]\nkontingent=1000001\n")
                                          << QStringLiteral("erlaubt sind 100 bis 1000000");
        QTest::newRow("doppelt") << QByteArray("[youtube]\naktiv=nein\naktiv=nein\n") << QStringLiteral("«aktiv» doppelt");
        QTest::newRow("unbekannt") << QByteArray("[youtube]\nkanal=x\n") << QStringLiteral("unbekannte Angabe «kanal»");
    }

    void parseYouTubeInvalid()
    {
        QFETCH(QByteArray, text);
        QFETCH(QString, message);
        CoreSettings s;
        QString error;
        QVERIFY(!parseCoreSettings(text, {8081, QString()}, &s, &error));
        QVERIFY2(error.contains(message), qPrintable(error));
    }

    // P16 B6: Abschnitt [farbwahl]. Ohne Abschnitt: Kosten 250, Halbwertszeit 30 min (Entscheid Lotse 10).
    void parseColorVote()
    {
        const CoreSettings defaults{8081, QString()};
        CoreSettings s;
        QString error;
        QVERIFY(parseCoreSettings("[overlay-server]\nport=8090\n", defaults, &s, &error));
        QCOMPARE(s.colorVoteCost, 250);
        QCOMPARE(s.colorVoteHalfLifeMinutes, 30);
        QVERIFY2(parseCoreSettings("[farbwahl]\nkosten=1\nhalbwertszeit_min=1440\n", defaults, &s, &error), qPrintable(error));
        QCOMPARE(s.colorVoteCost, 1);
        QCOMPARE(s.colorVoteHalfLifeMinutes, 1440);
        CoreSettings written{8090, QString()};
        QVERIFY(serializeCoreSettings(written).contains("[farbwahl]\nkosten=250\nhalbwertszeit_min=30\n"));
        written.colorVoteCost = 1000;
        written.colorVoteHalfLifeMinutes = 5;
        QVERIFY2(parseCoreSettings(serializeCoreSettings(written), defaults, &s, &error), qPrintable(error));
        QCOMPARE(s, written);
    }

    void parseColorVoteInvalid_data()
    {
        QTest::addColumn<QByteArray>("text");
        QTest::addColumn<QString>("message");
        QTest::newRow("Kosten 0") << QByteArray("[farbwahl]\nkosten=0\n") << QStringLiteral("erlaubt sind 1 bis 1000000");
        QTest::newRow("Kosten gross") << QByteArray("[farbwahl]\nkosten=1000001\n") << QStringLiteral("erlaubt sind 1 bis 1000000");
        QTest::newRow("Kosten Text") << QByteArray("[farbwahl]\nkosten=viel\n") << QStringLiteral("keine ganze Zahl");
        QTest::newRow("Halbwertszeit 0") << QByteArray("[farbwahl]\nhalbwertszeit_min=0\n") << QStringLiteral("erlaubt sind 1 bis 1440 min");
        QTest::newRow("Halbwertszeit gross") << QByteArray("[farbwahl]\nhalbwertszeit_min=1441\n") << QStringLiteral("erlaubt sind 1 bis 1440 min");
        QTest::newRow("doppelt") << QByteArray("[farbwahl]\nkosten=1\nkosten=2\n") << QStringLiteral("«kosten» doppelt");
        QTest::newRow("unbekannt") << QByteArray("[farbwahl]\nfarbe=rot\n") << QStringLiteral("unbekannte Angabe «farbe»");
    }

    void parseColorVoteInvalid()
    {
        QFETCH(QByteArray, text);
        QFETCH(QString, message);
        CoreSettings s;
        QString error;
        QVERIFY(!parseCoreSettings(text, {8081, QString()}, &s, &error));
        QVERIFY2(error.contains(message), qPrintable(error));
    }

    void changeYouTube()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("kern.ini"));
        int calls = 0;
        CoreSettingsStore store(path, {8081, QString()}, FakeDetector{QString(), QStringLiteral("keine Route"), &calls});
        QStringList log;
        QStringList warnings;
        store.load(&log, &warnings);
        QString error;
        // Einschalten braucht eine Client-ID
        CoreSettingsChange change;
        change.youtubeEnabled = true;
        QVERIFY(!change.isEmpty());
        QVERIFY(store.checkChange(change).contains(QStringLiteral("braucht die Client-ID")));
        QVERIFY(!store.change(change, &error));
        QCOMPARE(store.settings().youtubeEnabled, false);
        change.youtubeClientId = QStringLiteral("testclient.apps.googleusercontent.com");
        change.youtubeQuota = 5000;
        QVERIFY2(store.change(change, &error), qPrintable(error));
        QCOMPARE(store.settings().youtubeEnabled, true);
        QCOMPARE(store.settings().youtubeQuota, 5000);
        QVERIFY(readFile(path).contains("[youtube]\naktiv=ja\nclient-id=testclient.apps.googleusercontent.com\n"
                                        "kontingent=5000\n"));
        // Client-ID leeren geht nur, wenn YouTube gleichzeitig aus ist
        CoreSettingsChange clear;
        clear.youtubeClientId = QString();
        QVERIFY(!store.change(clear, &error));
        clear.youtubeEnabled = false;
        QVERIFY2(store.change(clear, &error), qPrintable(error));
        CoreSettingsChange wrong;
        wrong.youtubeQuota = 50;
        QVERIFY(!wrong.isEmpty());
        QVERIFY(!store.change(wrong, &error));
        QVERIFY2(error.contains(QStringLiteral("Tageskontingent 50 ungültig")), qPrintable(error));
        QCOMPARE(store.settings().youtubeQuota, 5000);
    }

    void changeColorVote()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("kern.ini"));
        int calls = 0;
        CoreSettingsStore store(path, {8081, QString()}, FakeDetector{QString(), QStringLiteral("keine Route"), &calls});
        QStringList log;
        QStringList warnings;
        store.load(&log, &warnings);
        QString error;
        CoreSettingsChange change;
        change.colorVoteCost = 500;
        change.colorVoteHalfLifeMinutes = 60;
        QVERIFY(!change.isEmpty());
        QVERIFY2(store.change(change, &error), qPrintable(error));
        QVERIFY(readFile(path).contains("[farbwahl]\nkosten=500\nhalbwertszeit_min=60\n"));
        CoreSettingsChange wrong;
        wrong.colorVoteHalfLifeMinutes = 0;
        QVERIFY(!store.change(wrong, &error));
        QVERIFY2(error.contains(QStringLiteral("Halbwertszeit der Farbwahl 0 min ungültig")), qPrintable(error));
        QCOMPARE(store.settings().colorVoteHalfLifeMinutes, 60);
    }

    // P17 B1: [farbwahl] modus und runde_min. Ohne Angabe: kanalpunkte, 5 min (Entscheid Lotse 3).
    void parseColorMode()
    {
        const CoreSettings defaults{8081, QString()};
        CoreSettings s;
        QString error;
        QVERIFY(parseCoreSettings("[farbwahl]\nkosten=250\n", defaults, &s, &error));
        QCOMPARE(s.colorMode, ReglerMode::Points);
        QCOMPARE(s.colorCycleMinutes, 5);
        QVERIFY2(parseCoreSettings("[farbwahl]\nmodus=automatisch\nrunde_min=10\n", defaults, &s, &error), qPrintable(error));
        QCOMPARE(s.colorMode, ReglerMode::Auto);
        QCOMPARE(s.colorCycleMinutes, 10);
        CoreSettings written{8090, QString()};
        QVERIFY(serializeCoreSettings(written).contains("halbwertszeit_min=30\nmodus=kanalpunkte\nrunde_min=5\n"));
        written.colorMode = ReglerMode::Auto;
        written.colorCycleMinutes = 1;
        QVERIFY2(parseCoreSettings(serializeCoreSettings(written), defaults, &s, &error), qPrintable(error));
        QCOMPARE(s, written);
        for (const auto &[text, message] :
             {std::pair{QByteArray("[farbwahl]\nmodus=auto\n"), QStringLiteral("kanalpunkte, automatisch oder fest")},
              std::pair{QByteArray("[farbwahl]\nrunde_min=0\n"), QStringLiteral("erlaubt sind 1 bis 10 min")},
              std::pair{QByteArray("[farbwahl]\nrunde_min=11\n"), QStringLiteral("erlaubt sind 1 bis 10 min")},
              std::pair{QByteArray("[farbwahl]\nrunde_min=kurz\n"), QStringLiteral("keine ganze Zahl")}}) {
            QVERIFY(!parseCoreSettings(text, defaults, &s, &error));
            QVERIFY2(error.contains(message), qPrintable(error));
        }
    }

    void changeColorMode()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("kern.ini"));
        int calls = 0;
        CoreSettingsStore store(path, {8081, QString()}, FakeDetector{QString(), QStringLiteral("keine Route"), &calls});
        QStringList log;
        QStringList warnings;
        store.load(&log, &warnings);
        QString error;
        CoreSettingsChange change;
        change.colorMode = ReglerMode::Auto;
        QVERIFY(!change.isEmpty());
        QVERIFY2(store.change(change, &error), qPrintable(error));
        QVERIFY(readFile(path).contains("modus=automatisch\nrunde_min=5\n"));
        CoreSettingsChange cycle;
        cycle.colorCycleMinutes = 3;
        QVERIFY(!cycle.isEmpty());
        QVERIFY2(store.change(cycle, &error), qPrintable(error));
        QCOMPARE(store.settings().colorMode, ReglerMode::Auto); // Teiländerung
        QCOMPARE(store.settings().colorCycleMinutes, 3);
        CoreSettingsChange wrong;
        wrong.colorCycleMinutes = 11;
        QVERIFY(!store.change(wrong, &error));
        QVERIFY2(error.contains(QStringLiteral("Runde des Durchlaufs 11 min ungültig")), qPrintable(error));
        QCOMPARE(store.settings().colorCycleMinutes, 3);
    }

    // P17b-1: [farbwahl] modus=fest und farbton (0 bis 359,5 in Schritten von 0,5). Ohne Angabe: 195.
    void parseColorFixed()
    {
        const CoreSettings defaults{8081, QString()};
        CoreSettings s;
        QString error;
        QVERIFY(parseCoreSettings("[farbwahl]\nkosten=250\n", defaults, &s, &error));
        QCOMPARE(s.colorFixedHue, 195.0);
        QVERIFY2(parseCoreSettings("[farbwahl]\nmodus=fest\nfarbton=12.5\n", defaults, &s, &error), qPrintable(error));
        QCOMPARE(s.colorMode, ReglerMode::Fixed);
        QCOMPARE(s.colorFixedHue, 12.5);
        QVERIFY2(parseCoreSettings("[farbwahl]\nfarbton=0\n", defaults, &s, &error), qPrintable(error));
        QCOMPARE(s.colorFixedHue, 0.0);
        QVERIFY2(parseCoreSettings("[farbwahl]\nfarbton=359.5\n", defaults, &s, &error), qPrintable(error));
        QCOMPARE(s.colorFixedHue, 359.5);
        CoreSettings written{8090, QString()};
        QVERIFY(serializeCoreSettings(written).contains("modus=kanalpunkte\nrunde_min=5\nfarbton=195\n"));
        QVERIFY(serializeCoreSettings(written).contains("# farbton (0 bis 359.5 in Schritten von 0.5)"));
        written.colorMode = ReglerMode::Fixed;
        written.colorFixedHue = 287.5;
        QVERIFY(serializeCoreSettings(written).contains("modus=fest\nrunde_min=5\nfarbton=287.5\n"));
        QVERIFY2(parseCoreSettings(serializeCoreSettings(written), defaults, &s, &error), qPrintable(error));
        QCOMPARE(s, written);
        for (const auto &[text, message] :
             {std::pair{QByteArray("[farbwahl]\nmodus=fixed\n"), QStringLiteral("kanalpunkte, automatisch oder fest")},
              std::pair{QByteArray("[farbwahl]\nfarbton=360\n"), QStringLiteral("Fester Farbton 360 Grad ungültig")},
              std::pair{QByteArray("[farbwahl]\nfarbton=-0.5\n"), QStringLiteral("erlaubt sind 0 bis 359,5 Grad")},
              std::pair{QByteArray("[farbwahl]\nfarbton=12.25\n"), QStringLiteral("in Schritten von 0,5")},
              std::pair{QByteArray("[farbwahl]\nfarbton=nan\n"), QStringLiteral("Farbton")},
              std::pair{QByteArray("[farbwahl]\nfarbton=12,5\n"), QStringLiteral("keine Zahl")},
              std::pair{QByteArray("[farbwahl]\nfarbton=rot\n"), QStringLiteral("keine Zahl")}}) {
            QVERIFY2(!parseCoreSettings(text, defaults, &s, &error), text.constData());
            QVERIFY2(error.contains(message), qPrintable(error));
        }
    }

    void changeColorFixed()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("kern.ini"));
        int calls = 0;
        CoreSettingsStore store(path, {8081, QString()}, FakeDetector{QString(), QStringLiteral("keine Route"), &calls});
        QStringList log;
        QStringList warnings;
        store.load(&log, &warnings);
        QString error;
        CoreSettingsChange change;
        change.colorMode = ReglerMode::Fixed;
        change.colorFixedHue = 42.5;
        QVERIFY2(store.change(change, &error), qPrintable(error));
        QVERIFY(readFile(path).contains("modus=fest\nrunde_min=5\nfarbton=42.5\n"));
        CoreSettingsChange hue;
        hue.colorFixedHue = 300;
        QVERIFY(!hue.isEmpty());
        QVERIFY2(store.change(hue, &error), qPrintable(error));
        QCOMPARE(store.settings().colorMode, ReglerMode::Fixed); // Teiländerung
        QCOMPARE(store.settings().colorFixedHue, 300.0);
        CoreSettingsChange wrong;
        wrong.colorFixedHue = 359.75;
        QVERIFY(!store.change(wrong, &error));
        QVERIFY2(error.contains(QStringLiteral("Fester Farbton 359.75 Grad ungültig")), qPrintable(error));
        QCOMPARE(store.settings().colorFixedHue, 300.0);
    }

    // P12b b3: Abschnitt [ton-video]. Ohne Abschnitt: kein Ausgang, Versatz 0 (Dateien von vor P12b).
    void parseAudio()
    {
        const CoreSettings defaults{8081, QString()};
        const QString video = QString::fromLatin1(kAudioPurposeVideo);
        const QString actions = QString::fromLatin1(kAudioPurposeActions);
        CoreSettings s;
        QString error;
        QCOMPARE(audioPurposeIds(), (QStringList{video, actions}));
        QVERIFY(parseCoreSettings("[overlay-server]\nport=8090\n", defaults, &s, &error));
        QCOMPARE(s.audioRoutes, CoreSettings::defaultAudioRoutes());
        QCOMPARE(s.audioRoutes.keys(), (QStringList{actions, video})); // QMap sortiert
        QCOMPARE(s.audioRoutes.value(video), AudioRoute());
        QCOMPARE(s.audioRoutes.value(actions), AudioRoute());
        // P14 t: [ton-aktionen] unabhängig von [ton-video]
        QVERIFY2(parseCoreSettings("[ton-aktionen]\nausgang=test_bot.analog-stereo\n", defaults, &s, &error),
                 qPrintable(error));
        QCOMPARE(s.audioRoutes.value(actions), (AudioRoute{QStringLiteral("test_bot.analog-stereo"), 0}));
        QCOMPARE(s.audioRoutes.value(video), AudioRoute());
        QVERIFY2(parseCoreSettings("[ton-video]\nausgang = test_ausgang.analog-stereo \nversatz_ms=-120\n", defaults,
                                   &s, &error),
                 qPrintable(error));
        QCOMPARE(s.audioRoutes.value(video), (AudioRoute{QStringLiteral("test_ausgang.analog-stereo"), -120}));
        QCOMPARE(s.port, 8081);
        // Fehlende Angabe gilt mit dem Standardwert
        QVERIFY(parseCoreSettings("[ton-video]\nversatz_ms=500\n", defaults, &s, &error));
        QCOMPARE(s.audioRoutes.value(video), (AudioRoute{QString(), 500}));
        // Hin und zurück, auch an den Grenzen und mit Umlauten
        for (const AudioRoute &route : {AudioRoute{}, AudioRoute{QStringLiteral("a"), kAudioOffsetMinMs},
                                        AudioRoute{QStringLiteral("Gerät für Tests"), kAudioOffsetMaxMs},
                                        AudioRoute{QString(kAudioOutputMaxLength, QLatin1Char('x')), 0}}) {
            CoreSettings written{8090, QString()};
            written.audioRoutes[video] = route;
            QVERIFY2(parseCoreSettings(serializeCoreSettings(written), defaults, &s, &error), qPrintable(error));
            QCOMPARE(s, written);
        }
        QVERIFY(serializeCoreSettings({8090, QString()}).contains("\n[ton-video]\nausgang=\nversatz_ms=0\n"));
        QVERIFY(serializeCoreSettings({8090, QString()}).contains("\n[ton-aktionen]\nausgang=\nversatz_ms=0\n"));
    }

    void parseAudioInvalid_data()
    {
        QTest::addColumn<QByteArray>("text");
        QTest::addColumn<QString>("message");
        QTest::newRow("Versatz zu klein") << QByteArray("[ton-video]\nversatz_ms=-501\n")
                                          << QStringLiteral("Zeile 2: Versatz -501 ms ungültig, erlaubt sind -500 bis 500 ms");
        QTest::newRow("Versatz zu gross") << QByteArray("[ton-video]\nversatz_ms=501\n")
                                          << QStringLiteral("Versatz 501 ms ungültig");
        QTest::newRow("Versatz Text") << QByteArray("[ton-video]\nversatz_ms=zehn\n")
                                      << QStringLiteral("Versatz «zehn» ist keine ganze Zahl");
        QTest::newRow("Versatz Bruch") << QByteArray("[ton-video]\nversatz_ms=1.5\n")
                                       << QStringLiteral("keine ganze Zahl");
        QTest::newRow("Ausgang zu lang") << QByteArray("[ton-video]\nausgang=" + QByteArray(257, 'a') + "\n")
                                         << QStringLiteral("zu lang (257 Zeichen, höchstens 256)");
        QTest::newRow("Ausgang Steuerzeichen") << QByteArray("[ton-video]\nausgang=a\tb\n")
                                               << QStringLiteral("Steuerzeichen");
        QTest::newRow("doppelt") << QByteArray("[ton-video]\nausgang=a\nausgang=b\n")
                                 << QStringLiteral("Zeile 3: «ausgang» doppelt");
        QTest::newRow("unbekannt") << QByteArray("[ton-video]\nlautstaerke=1\n")
                                   << QStringLiteral("unbekannte Angabe «lautstaerke»");
        QTest::newRow("unbekannter Zweck") << QByteArray("[ton-musik]\nausgang=a\n")
                                           << QStringLiteral("unbekannter Abschnitt [ton-musik]");
    }

    void parseAudioInvalid()
    {
        QFETCH(QByteArray, text);
        QFETCH(QString, message);
        CoreSettings s;
        QString error;
        QVERIFY(!parseCoreSettings(text, {8081, QString()}, &s, &error));
        QVERIFY2(error.contains(message), qPrintable(error));
    }

    void changeAudio()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("kern.ini"));
        const QString video = QString::fromLatin1(kAudioPurposeVideo);
        int calls = 0;
        CoreSettingsStore store(path, {8081, QString()}, FakeDetector{QString(), QStringLiteral("keine Route"), &calls});
        QStringList log;
        QStringList warnings;
        store.load(&log, &warnings);
        QString error;
        // Nur der Ausgang: Versatz bleibt
        CoreSettingsChange change;
        change.audioRoutes.insert(video, AudioRouteChange{QStringLiteral("test_ausgang"), std::nullopt});
        QVERIFY(!change.isEmpty());
        QVERIFY(store.checkChange(change).isEmpty());
        QVERIFY2(store.change(change, &error), qPrintable(error));
        QCOMPARE(store.settings().audioRoutes.value(video), (AudioRoute{QStringLiteral("test_ausgang"), 0}));
        QVERIFY(readFile(path).contains("[ton-video]\nausgang=test_ausgang\nversatz_ms=0\n"));
        // Nur der Versatz: Ausgang bleibt
        change.audioRoutes[video] = AudioRouteChange{std::nullopt, -40};
        QVERIFY2(store.change(change, &error), qPrintable(error));
        QCOMPARE(store.settings().audioRoutes.value(video), (AudioRoute{QStringLiteral("test_ausgang"), -40}));
        QCOMPARE(readFile(path), serializeCoreSettings(store.settings()));
        // Leerer Ausgang = kein Ausgang
        change.audioRoutes[video] = AudioRouteChange{QString(), std::nullopt};
        QVERIFY2(store.change(change, &error), qPrintable(error));
        QCOMPARE(store.settings().audioRoutes.value(video), (AudioRoute{QString(), -40}));

        // Abweisungen: Werte und Datei unverändert
        const CoreSettings before = store.settings();
        const QByteArray file = readFile(path);
        const auto audio = [](const QString &purpose, const AudioRouteChange &route, std::optional<int> port = {}) {
            CoreSettingsChange c;
            c.port = port;
            c.audioRoutes.insert(purpose, route);
            return c;
        };
        const QList<QPair<CoreSettingsChange, QString>> invalid = {
            {audio(video, AudioRouteChange{std::nullopt, 501}), QStringLiteral("Versatz 501 ms ungültig")},
            {audio(video, AudioRouteChange{QStringLiteral("a\nb"), std::nullopt}), QStringLiteral("Steuerzeichen")},
            {audio(video, AudioRouteChange{QStringLiteral(" a"), std::nullopt}), QStringLiteral("Leerzeichen am Rand")},
            {audio(QStringLiteral("musik"), AudioRouteChange{QStringLiteral("a"), 0}),
             QStringLiteral("Unbekannter Zweck des Tons «musik»")},
            {audio(video, AudioRouteChange{}), QStringLiteral("Keine Einstellung für den Ton «video»")},
            // Gültiger Port neben ungültigem Ton: alles abgewiesen
            {audio(video, AudioRouteChange{std::nullopt, -501}, 9000), QStringLiteral("Versatz -501 ms ungültig")},
        };
        for (const auto &[c, message] : invalid) {
            QVERIFY2(store.checkChange(c).contains(message), qPrintable(store.checkChange(c)));
            QVERIFY(!store.change(c, &error));
            QVERIFY2(error.contains(message), qPrintable(error));
            QCOMPARE(store.settings(), before);
            QCOMPARE(readFile(path), file);
        }
    }

    void parseInvalid_data()
    {
        QTest::addColumn<QByteArray>("text");
        QTest::addColumn<QString>("message");
        QTest::newRow("Port zu klein") << QByteArray("[overlay-server]\nport=80\n")
                                       << QStringLiteral("Zeile 2: Port 80 ungültig");
        QTest::newRow("Port zu gross") << QByteArray("[overlay-server]\nport=40000\n")
                                       << QStringLiteral("Zeile 2: Port 40000 ungültig");
        QTest::newRow("Port Text") << QByteArray("[overlay-server]\nport=acht\n")
                                   << QStringLiteral("keine ganze Zahl");
        QTest::newRow("Adresse") << QByteArray("[overlay-server]\nadresse-im-heimnetz=127.0.0.1\n")
                                 << QStringLiteral("keine Adresse im Heimnetz");
        QTest::newRow("unbekannte Angabe") << QByteArray("[overlay-server]\nhost=1\n")
                                           << QStringLiteral("unbekannte Angabe «host»");
        QTest::newRow("unbekannter Abschnitt") << QByteArray("[server]\nport=8080\n")
                                               << QStringLiteral("unbekannter Abschnitt [server]");
        QTest::newRow("vor dem Abschnitt") << QByteArray("port=8080\n") << QStringLiteral("steht vor");
        QTest::newRow("doppelt") << QByteArray("[overlay-server]\nport=8080\nport=8081\n")
                                 << QStringLiteral("Zeile 3: «port» doppelt");
        QTest::newRow("ohne =") << QByteArray("[overlay-server]\nport\n") << QStringLiteral("Name=Wert");
    }

    void parseInvalid()
    {
        QFETCH(QByteArray, text);
        QFETCH(QString, message);
        CoreSettings s{1, QStringLiteral("x")};
        QString error;
        QVERIFY(!parseCoreSettings(text, {8081, QString()}, &s, &error));
        QVERIFY2(error.contains(message), qPrintable(error));
        QCOMPARE(s, (CoreSettings{1, QStringLiteral("x")})); // bei Fehler unverändert
    }

    void addressFromRoute_data()
    {
        QTest::addColumn<QString>("set");
        QTest::addColumn<QString>("address");
        QTest::addColumn<QString>("iface");
        QTest::addColumn<QString>("reason");
        QTest::newRow("heimnetz") << QStringLiteral("heimnetz") << QStringLiteral("192.0.2.9")
                                  << QStringLiteral("enp3s0") << QString();
        // link-local 169.254.x.x wird übersprungen
        QTest::newRow("messung1") << QStringLiteral("messung1") << QStringLiteral("172.20.10.2")
                                  << QStringLiteral("enx020000000001") << QString();
        QTest::newRow("ohne-route") << QStringLiteral("ohne-route") << QString() << QString()
                                    << QStringLiteral("keine Standardroute mit IPv4");
    }

    void addressFromRoute()
    {
        QFETCH(QString, set);
        QFETCH(QString, address);
        QFETCH(QString, iface);
        QFETCH(QString, reason);
        const QByteArray route = readFile(kData + QLatin1Char('/') + set + QStringLiteral("/net/route"));
        QVERIFY(!route.isEmpty());
        QString gotIface;
        QString gotReason;
        QCOMPARE(homeAddressFromRoute(route, studioAddresses, &gotIface, &gotReason), address);
        QCOMPARE(gotIface, iface);
        QCOMPARE(gotReason, reason);
    }

    void addressFromRouteWithoutIpv4()
    {
        const QByteArray route = readFile(kData + QStringLiteral("/heimnetz/net/route"));
        QString reason;
        const auto onlyV6 = [](const QString &) {
            return QList<QHostAddress>{QHostAddress(QStringLiteral("fe80::1")),
                                       QHostAddress(QStringLiteral("169.254.1.1"))};
        };
        QCOMPARE(homeAddressFromRoute(route, onlyV6, nullptr, &reason), QString());
        QCOMPARE(reason, QStringLiteral("Netzwerkkarte enp3s0 der Standardroute hat keine IPv4-Adresse"));
    }

    // Auf dem Studio-PC am 2026-11-03: Standardroute über enp3s0 mit 192.0.2.9. Auf einem
    // anderen Gerät nur, dass das Ergebnis gültig ist.
    void detectOnThisMachine()
    {
        QString iface;
        QString reason;
        const QString address = detectHomeAddress(&iface, &reason);
        qInfo("Erkannt: %s über %s (%s)", qPrintable(address), qPrintable(iface), qPrintable(reason));
        QVERIFY(validateHomeAddress(address).isEmpty());
        QCOMPARE(address.isEmpty(), !reason.isEmpty());
    }

    void storeCreatesFileAndDetectsOnce()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("ordner/kern.ini")); // Ordner fehlt noch
        int calls = 0;
        CoreSettingsStore store(path, {8081, QString()}, FakeDetector{QStringLiteral("192.0.2.9"), {}, &calls});
        QStringList log;
        QStringList warnings;
        store.load(&log, &warnings);
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
        QCOMPARE(calls, 1);
        QCOMPARE(store.settings(), (CoreSettings{8081, QStringLiteral("192.0.2.9")}));
        QCOMPARE(log, (QStringList{
                          QStringLiteral("Einstellungen: Adresse im Heimnetz 192.0.2.9 eingetragen "
                                         "(Netzwerkkarte enp3s0 der Standardroute)"),
                          QStringLiteral("Einstellungen: %1 angelegt").arg(path),
                          QStringLiteral("Einstellungen: Port 8081, Adresse im Heimnetz 192.0.2.9 (%1)").arg(path)}));
        QCOMPARE(readFile(path), serializeCoreSettings(store.settings()));

        // Zweiter Start: Adresse steht in der Datei, nicht neu ermitteln, Datei nicht schreiben.
        const ino_t before = inode(path);
        int calls2 = 0;
        CoreSettingsStore again(path, {8081, QString()}, FakeDetector{QStringLiteral("10.0.0.5"), {}, &calls2});
        log.clear();
        again.load(&log, &warnings);
        QCOMPARE(calls2, 0);
        QCOMPARE(again.settings().homeAddress, QStringLiteral("192.0.2.9"));
        QCOMPARE(inode(path), before);
        QCOMPARE(log.size(), 1);
    }

    void storeWithoutRoute()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("kern.ini"));
        int calls = 0;
        CoreSettingsStore store(path, {8080, QString()}, FakeDetector{QString(), QStringLiteral("keine Standardroute mit IPv4"), &calls});
        QStringList log;
        QStringList warnings;
        store.load(&log, &warnings);
        QCOMPARE(warnings, QStringList{QStringLiteral("Einstellungen: keine Standardroute mit IPv4, Adresse im "
                                                      "Heimnetz bleibt leer")});
        QCOMPARE(store.settings(), (CoreSettings{8080, QString()}));
        // Datei trotzdem angelegt (Port), Adresse leer; beim nächsten Start neuer Versuch.
        QCOMPARE(readFile(path), serializeCoreSettings({8080, QString()}));
        CoreSettingsStore again(path, {8080, QString()}, FakeDetector{QStringLiteral("192.0.2.9"), {}, &calls});
        again.load(&log, &warnings);
        QCOMPARE(calls, 2);
        QCOMPARE(again.settings().homeAddress, QStringLiteral("192.0.2.9"));
    }

    // P10b, Punkt 85: Leere Adresse alle 2 s (hier 50 ms) aus der Standardroute eintragen, ohne
    // Neustart. Die Route und die Adressen der Netzwerkkarten wechseln im Test wie beim Einstecken
    // des Kabels: zuerst keine Standardroute (tests/daten/proc/ohne-route), dann enp3s0 ohne
    // IPv4, dann mit 192.0.2.9 (tests/daten/proc/heimnetz).
    void watcherFillsMissingAddress()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("kern.ini"));
        QByteArray route = readFile(kData + QStringLiteral("/ohne-route/net/route"));
        QList<QHostAddress> addresses;
        const auto addressesOf = [&addresses](const QString &iface) {
            return iface == QStringLiteral("enp3s0") ? addresses : QList<QHostAddress>{};
        };
        int calls = 0;
        const auto detector = [&](QString *iface, QString *reason) {
            ++calls;
            return homeAddressFromRoute(route, addressesOf, iface, reason);
        };
        CoreSettingsStore store(path, {8081, QString()}, detector);
        QStringList log;
        QStringList warnings;
        store.load(&log, &warnings);
        QCOMPARE(store.settings().homeAddress, QString());
        HomeAddressWatcher watcher(&store, 50);
        QSignalSpy filled(&watcher, &HomeAddressWatcher::filled);
        QTest::qWait(300);
        QCOMPARE(filled.size(), 0);
        QVERIFY(calls >= 3);
        QCOMPARE(readFile(path), serializeCoreSettings({8081, QString()}));
        // Kabel eingesteckt, Karte noch ohne IPv4 (nur link-local)
        route = readFile(kData + QStringLiteral("/heimnetz/net/route"));
        addresses = {QHostAddress(QStringLiteral("fe80::1")), QHostAddress(QStringLiteral("169.254.7.7"))};
        QTest::qWait(200);
        QCOMPARE(filled.size(), 0);
        // DHCP fertig: eingetragen und gespeichert
        addresses.append(QHostAddress(QStringLiteral("192.0.2.9")));
        QVERIFY(filled.wait(2000));
        QCOMPARE(filled.size(), 1);
        QCOMPARE(filled.first().first().toString(),
                 QStringLiteral("Einstellungen: Adresse im Heimnetz 192.0.2.9 eingetragen (Netzwerkkarte "
                                "enp3s0 der Standardroute, ohne Neustart)"));
        QCOMPARE(store.settings(), (CoreSettings{8081, QStringLiteral("192.0.2.9")}));
        QCOMPARE(readFile(path), serializeCoreSettings(store.settings()));
        // Danach nichts mehr: Adresse ist gesetzt, auch wenn die Route wechselt
        const int callsAfter = calls;
        addresses = {QHostAddress(QStringLiteral("10.0.0.5"))};
        QTest::qWait(200);
        QCOMPARE(filled.size(), 1);
        QCOMPARE(calls, callsAfter);
        QCOMPARE(store.settings().homeAddress, QStringLiteral("192.0.2.9"));
        // Wieder leer gestellt (zum Beispiel im Dialog): wieder eingetragen
        QString error;
        addresses = {QHostAddress(QStringLiteral("192.0.2.9"))};
        QVERIFY2(store.change(std::nullopt, QString(), &error), qPrintable(error));
        QVERIFY(filled.wait(2000));
        QCOMPARE(store.settings().homeAddress, QStringLiteral("192.0.2.9"));
    }

    // Ungültige Datei: nichts eintragen, Datei bleibt unverändert.
    void watcherLeavesInvalidFile()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("kern.ini"));
        const QByteArray broken("[overlay-server]\nport=99999\n");
        QVERIFY(writeFile(path, broken));
        int calls = 0;
        CoreSettingsStore store(path, {8081, QString()}, FakeDetector{QStringLiteral("192.0.2.9"), {}, &calls});
        QStringList log;
        QStringList warnings;
        store.load(&log, &warnings);
        HomeAddressWatcher watcher(&store, 20);
        QSignalSpy filled(&watcher, &HomeAddressWatcher::filled);
        QTest::qWait(150);
        QCOMPARE(filled.size(), 0);
        QCOMPARE(calls, 0);
        QCOMPARE(readFile(path), broken);
    }

    void invalidFileStaysUntouched()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("kern.ini"));
        const QByteArray broken("[overlay-server]\nport=99999\nadresse-im-heimnetz=\n");
        QVERIFY(writeFile(path, broken));
        int calls = 0;
        CoreSettingsStore store(path, {8081, QString()}, FakeDetector{QStringLiteral("192.0.2.9"), {}, &calls});
        QStringList log;
        QStringList warnings;
        store.load(&log, &warnings);
        QCOMPARE(warnings.size(), 1);
        QVERIFY2(warnings.first().contains(QStringLiteral("Port 99999 ungültig")), qPrintable(warnings.first()));
        QVERIFY(!store.fileError().isEmpty());
        QCOMPARE(store.settings(), (CoreSettings{8081, QString()}));
        QCOMPARE(calls, 0); // keine Erkennung, nichts schreiben
        QString error;
        QVERIFY(!store.change(8090, std::nullopt, &error));
        QVERIFY2(error.contains(QStringLiteral("«Auf Standardwerte zurücksetzen»")), qPrintable(error));
        QCOMPARE(readFile(path), broken);
    }

    // P10, Punkt 77: ungültige Datei umbenennen, Standardwerte mit erkannter Adresse schreiben.
    void resetInvalidFile()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("kern.ini"));
        const QByteArray broken("[overlay-server]\nport=99999\nadresse-im-heimnetz=\n");
        QVERIFY(writeFile(path, broken));
        int calls = 0;
        CoreSettingsStore store(path, {8081, QString()}, FakeDetector{QStringLiteral("192.0.2.9"), {}, &calls});
        QStringList log;
        QStringList warnings;
        store.load(&log, &warnings);
        QVERIFY(!store.fileError().isEmpty());
        const QDateTime when(QDate(2026, 11, 4), QTime(13, 2, 3));
        const QString renamedPath = path + QStringLiteral(".ungueltig-2026-11-04_13-02-03");
        QCOMPARE(invalidSettingsPath(path, when), renamedPath);
        // Name schon vergeben: nichts geändert
        QVERIFY(writeFile(renamedPath, "anders"));
        QString renamed;
        QStringList resetLog;
        QString error;
        QVERIFY(!store.resetInvalid(when, &renamed, &resetLog, &error));
        QVERIFY2(error.contains(QStringLiteral("gibt es schon")), qPrintable(error));
        QCOMPARE(readFile(path), broken);
        QVERIFY(!store.fileError().isEmpty());
        QVERIFY(QFile::remove(renamedPath));

        QVERIFY2(store.resetInvalid(when, &renamed, &resetLog, &error), qPrintable(error));
        QCOMPARE(renamed, renamedPath);
        QCOMPARE(readFile(renamedPath), broken); // alte Datei unverändert aufbewahrt
        QCOMPARE(store.settings(), (CoreSettings{8081, QStringLiteral("192.0.2.9")}));
        QCOMPARE(readFile(path), serializeCoreSettings(store.settings()));
        QVERIFY(store.fileError().isEmpty());
        QCOMPARE(calls, 1);
        QVERIFY(resetLog.first().contains(QStringLiteral("Adresse im Heimnetz 192.0.2.9 eingetragen")));
        QVERIFY(resetLog.last().contains(QStringLiteral("ungültige Datei umbenannt in ") + renamedPath));
        // Danach wieder änderbar; eine gültige Datei setzt resetInvalid nicht zurück.
        QVERIFY2(store.change(8090, std::nullopt, &error), qPrintable(error));
        QVERIFY(!store.resetInvalid(when.addSecs(1), &renamed, &resetLog, &error));
        QVERIFY2(error.contains(QStringLiteral("ist gültig")), qPrintable(error));
        QCOMPARE(store.settings().port, 8090);
        // Neu geladen gilt die neue Datei.
        CoreSettingsStore again(path, {8081, QString()}, FakeDetector{QStringLiteral("10.0.0.5"), {}, &calls});
        again.load(&log, &warnings);
        QCOMPARE(again.settings(), (CoreSettings{8090, QStringLiteral("192.0.2.9")}));
    }

    // P10, Punkt 78: nur Adressen, die eine Netzwerkkarte dieses PCs gerade hat.
    void onlyAddressesOfThisPc()
    {
        QCOMPARE(checkLocalAddress(QStringLiteral("192.0.2.1"), {QStringLiteral("192.0.2.9")}),
                 QStringLiteral("192.0.2.1 gehört nicht zu diesem PC. Adressen dieses PCs: 192.0.2.9."));
        QCOMPARE(checkLocalAddress(QStringLiteral("192.0.2.1"), {QStringLiteral("10.0.0.2"), QStringLiteral("192.0.2.9")}),
                 QStringLiteral("192.0.2.1 gehört nicht zu diesem PC. Adressen dieses PCs: 10.0.0.2, 192.0.2.9."));
        QVERIFY(checkLocalAddress(QStringLiteral("192.0.2.1"), {}).contains(QStringLiteral("keine IPv4-Adresse")));
        QVERIFY(checkLocalAddress(QStringLiteral("192.0.2.9"), {QStringLiteral("192.0.2.9")}).isEmpty());
        QVERIFY(checkLocalAddress(QString(), {}).isEmpty());
        // Auf diesem PC: die erkannte Adresse gehört dazu, 127.x.x.x nicht
        const QStringList local = localIpv4Addresses();
        qInfo("Adressen dieses PCs: %s", qPrintable(local.join(QStringLiteral(", "))));
        for (const QString &a : local)
            QVERIFY(!a.startsWith(QStringLiteral("127.")) && !a.contains(QLatin1Char(':')));
        if (const QString detected = detectHomeAddress(); !detected.isEmpty())
            QVERIFY(local.contains(detected));

        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("kern.ini"));
        int calls = 0;
        CoreSettingsStore store(path, {8081, QString()}, FakeDetector{QStringLiteral("192.0.2.9"), {}, &calls},
                                [] { return QStringList{QStringLiteral("192.0.2.9")}; });
        QStringList log;
        QStringList warnings;
        store.load(&log, &warnings);
        const QByteArray before = readFile(path);
        QString error;
        QVERIFY(!store.change(9000, QStringLiteral("192.0.2.1"), &error));
        QCOMPARE(error, QStringLiteral("192.0.2.1 gehört nicht zu diesem PC. Adressen dieses PCs: 192.0.2.9."));
        QCOMPARE(readFile(path), before);
        // Die bisherige Adresse darf bleiben, auch wenn die Karte sie gerade nicht hat (Kabel weg).
        CoreSettingsStore unplugged(path, {8081, QString()}, FakeDetector{QString(), {}, &calls},
                                    [] { return QStringList(); });
        unplugged.load(&log, &warnings);
        QVERIFY2(unplugged.change(9000, QStringLiteral("192.0.2.9"), &error), qPrintable(error));
        QCOMPARE(unplugged.settings(), (CoreSettings{9000, QStringLiteral("192.0.2.9")}));
    }

    void changeValidatesAndWrites()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("kern.ini"));
        int calls = 0;
        CoreSettingsStore store(path, {8081, QString()}, FakeDetector{QStringLiteral("192.0.2.9"), {}, &calls},
                                [] { return QStringList{QStringLiteral("10.0.0.2"), QStringLiteral("192.0.2.9")}; });
        QStringList log;
        QStringList warnings;
        store.load(&log, &warnings);
        const QByteArray before = readFile(path);
        QString error;
        QVERIFY(!store.change(std::nullopt, std::nullopt, &error));
        QVERIFY(!store.change(80, std::nullopt, &error));
        QVERIFY(error.contains(QStringLiteral("1024 bis 32767")));
        // Ein ungültiger Wert verwirft die ganze Änderung, auch den gültigen Port.
        QVERIFY(!store.change(9000, QStringLiteral("192.0.2"), &error));
        QCOMPARE(store.settings(), (CoreSettings{8081, QStringLiteral("192.0.2.9")}));
        QCOMPARE(readFile(path), before);

        QVERIFY2(store.change(9000, QStringLiteral("10.0.0.2"), &error), qPrintable(error));
        QCOMPARE(store.settings(), (CoreSettings{9000, QStringLiteral("10.0.0.2")}));
        QCOMPARE(readFile(path), serializeCoreSettings(store.settings()));
        // Leere Adresse ist erlaubt.
        QVERIFY(store.change(std::nullopt, QString(), &error));
        QCOMPARE(store.settings(), (CoreSettings{9000, QString()}));
        // Gleicher Wert: nichts schreiben.
        const ino_t same = inode(path);
        QVERIFY(store.change(9000, std::nullopt, &error));
        QCOMPARE(inode(path), same);
    }

    // Atomar: QSaveFile schreibt eine neue Datei und benennt sie um (neue Inode). Ist der Ordner
    // schreibgeschützt, scheitert das, und die alte Datei bleibt ganz und gilt weiter.
    void atomicWrite()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("kern.ini"));
        int calls = 0;
        CoreSettingsStore store(path, {8081, QString()}, FakeDetector{QStringLiteral("192.0.2.9"), {}, &calls});
        QStringList log;
        QStringList warnings;
        store.load(&log, &warnings);
        const ino_t first = inode(path);
        QString error;
        QVERIFY(store.change(9001, std::nullopt, &error));
        QVERIFY(inode(path) != first);

        const QByteArray before = readFile(path);
        QVERIFY(QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        const bool changed = store.change(9002, std::nullopt, &error);
        QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        QVERIFY(!changed);
        QVERIFY2(error.contains(QStringLiteral("kann nicht geschrieben werden")), qPrintable(error));
        QCOMPARE(store.settings().port, 9001);
        QCOMPARE(readFile(path), before);
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden), QStringList{QStringLiteral("kern.ini")});
    }
};

QTEST_GUILESS_MAIN(TestCoreSettings)
#include "tst_kerneinstellungen.moc"
