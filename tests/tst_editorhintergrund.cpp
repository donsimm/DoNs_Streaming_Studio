// P16 N2 (Mangel M2 aus der Prüfstufe «Baustein»): Der Editor versorgt den Zeichner der
// Hintergrund-Quelle mit den Bildern des Nutzers (background_files) und der Farbwahl (color_vote)
// und zeichnet bei Änderungen neu (Plan P16 5.1, 5.2, 3.3). Echter Kern als Prozess mit eigenem
// Datenordner und eigenem XDG_CONFIG_HOME (Twitch, YouTube, OBS und Kamera-Dienst aus), Fenster
// ersetzt durch dss::CoreClient und SourceRenderer wie im Fenster (BackgroundRenderer::followCore
// mit dss::userBackgroundDir()). Die Farbe kommt über dss-cli probelauf-farbe (dss-core
// --vorfuehrung, nichts geht nach Twitch). Ohne Fenster (Regel 9), ohne Netz nach aussen.

#include "backgroundcolors.h"
#include "configpaths.h"
#include "coreclient.h"
#include "overlayimage.h"
#include "prozesshilfe.h"
#include "sourcerenderer.h"
#include "version.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QSignalSpy>
#include <QTest>

#include <cmath>

namespace {

constexpr int kWait = 8000;

// Testbilder im Ordner des Nutzers (hier: eigenes XDG_CONFIG_HOME): JPEG und zwei PNG mit Alpha
bool writeBackgroundImages(const QString &dir)
{
    if (!QDir().mkpath(dir))
        return false;
    QImage image(64, 36, QImage::Format_RGB32);
    image.fill(QColor(120, 90, 60));
    QImage waves(64, 36, QImage::Format_ARGB32);
    waves.fill(qRgba(255, 255, 255, 200));
    QImage glow(64, 36, QImage::Format_ARGB32);
    glow.fill(qRgba(255, 255, 255, 128));
    return image.save(dir + QStringLiteral("/bild.jpg"), "JPEG")
           && waves.save(dir + QStringLiteral("/maske-wellen.png"), "PNG")
           && glow.save(dir + QStringLiteral("/maske-glow.png"), "PNG");
}

} // namespace

class TestEditorBackground : public QObject
{
    Q_OBJECT

private slots:
    void followsCore();
};

void TestEditorBackground::followsCore()
{
    const QString configHome = testhelp::testConfigHome();
    // Dienste aus wie scripts/chatleistung.py: kein Verbindungsversuch nach aussen
    QFile ini(configHome + QStringLiteral("/dons-streaming-studio-entwicklung/kern.ini"));
    QVERIFY(ini.open(QIODevice::Append));
    ini.write("[obs]\naktiv=nein\n[twitch]\naktiv=nein\n[youtube]\naktiv=nein\n[kamera-dienst]\naktiv=nein\n");
    ini.close();
    // Fenster und Kern lesen denselben Ordner des Nutzers (userBackgroundDir)
    qputenv("XDG_CONFIG_HOME", configHome.toUtf8());
    const QString backgroundDir = dss::userBackgroundDir();
    QVERIFY2(backgroundDir.startsWith(configHome), qPrintable(backgroundDir));
    QVERIFY(writeBackgroundImages(backgroundDir));

    QTemporaryDir data;
    const auto runtime = testhelp::runtimeDir();
    QVERIFY(data.isValid() && runtime->isValid());
    const QString socketPath = runtime->filePath(QStringLiteral("kern.sock"));
    std::unique_ptr<QProcess> core = testhelp::startCore(data.path(), socketPath, configHome, {QStringLiteral("--vorfuehrung")});
    QString log;
    QVERIFY2(testhelp::waitForLog(core.get(), QStringLiteral("Overlay-Server lauscht"), &log, kWait), qPrintable(log));

    dss::CoreClient::Options opt;
    opt.socketPath = socketPath;
    opt.program = QStringLiteral("tst_editorhintergrund");
    opt.version = dss::version();
    opt.reconnectIntervalMs = 200;
    dss::CoreClient client(opt);

    // Wie im Fenster (mainwindowemotes.cpp): vor dem Verbinden angeschlossen
    SourceRenderer renderer;
    BackgroundRenderer &background = renderer.backgroundRenderer();
    QVERIFY(!background.hasImages());
    background.followCore(&client, backgroundDir);
    QSignalSpy changed(&renderer, &SourceRenderer::changed);
    client.start();
    QTRY_VERIFY_WITH_TIMEOUT(client.isConnected(), kWait);

    // Bilder nach background_files: geladen, Leinwand neu gezeichnet
    QTRY_VERIFY_WITH_TIMEOUT(background.hasImages(), kWait);
    QVERIFY(changed.count() >= 1);

    // Bild einer Hintergrund-Quelle mit Farbwahl: zuerst der feste Farbton des Kerns (keine Stimme,
    // P17b-3: Standard 195)
    dss::Overlay overlay;
    overlay.id = QUuid::createUuid();
    overlay.width = 320;
    overlay.height = 180;
    dss::Source s;
    s.id = QUuid::createUuid();
    s.kind = dss::SourceKind::Background;
    s.width = overlay.width;
    s.height = overlay.height;
    overlay.sources.append(s);
    QTRY_VERIFY_WITH_TIMEOUT(client.colorVote().has_value(), kWait);
    QVERIFY(!client.colorVote()->hue);
    QCOMPARE(background.currentHue(), 195.0);
    const QImage before = dss::renderOverlayImage(renderer, overlay);

    const auto probe = [&socketPath](const QString &color, int points) {
        const testhelp::CliResult cli = testhelp::runCliOnly({QStringLiteral("probelauf-farbe"), color,
                                                              QString::number(points), QStringLiteral("--verbindung"), socketPath});
        return cli.exitCode == 0 ? QString() : cli.err + cli.out;
    };

    // Probelauf Blau: erstes Ziel, P17b-3 mit Übergang vom festen Farbton (colorcore.cpp)
    changed.clear();
    QString error = probe(QStringLiteral("blau"), 300);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(client.colorVote() && client.colorVote()->hue, kWait);
    const double blue = *client.colorVote()->hue;
    QCOMPARE(client.colorVote()->fromHue, 195.0);
    QTRY_VERIFY_WITH_TIMEOUT(std::abs(dss::hueDelta(background.currentHue(), blue)) < 1e-6, 2 * dss::kHueTransitionMs);
    QVERIFY(changed.count() >= 1);
    QTRY_VERIFY_WITH_TIMEOUT(!background.transitionRunning(), kWait);
    const QImage blueImage = dss::renderOverlayImage(renderer, overlay);
    QVERIFY(blueImage != before);

    // Probelauf Rot mit mehr Punkten: neues Ziel, Übergang ab Blau mit 30 Bildern/s
    changed.clear();
    error = probe(QStringLiteral("rot"), 1000);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(client.colorVote() && client.colorVote()->hue && *client.colorVote()->hue != blue, kWait);
    const double target = *client.colorVote()->hue;
    QTRY_VERIFY_WITH_TIMEOUT(background.transitionRunning(), kWait);
    // Während des Übergangs: Farbton zwischen Start und Ziel, Leinwand im Takt neu
    const int atStart = changed.count();
    QTest::qWait(1000);
    const int frames = changed.count() - atStart;
    const double during = background.currentHue();
    qInfo("Übergang %.1f → %.1f: nach 1 s Farbton %.1f, %d Meldungen changed() in 1 s", blue, target, during, frames);
    QVERIFY2(frames >= 20, qPrintable(QString::number(frames)));
    QVERIFY2(std::abs(dss::hueDelta(blue, during)) > 0.5 && std::abs(dss::hueDelta(during, target)) > 0.5,
             qPrintable(QString::number(during)));
    // Am Ende: Zielfarbton, kein Takt mehr; das Bild ist ein anderes als vorher
    QTRY_VERIFY_WITH_TIMEOUT(!background.transitionRunning(), 2 * dss::kHueTransitionMs);
    QVERIFY2(std::abs(dss::hueDelta(background.currentHue(), target)) < 1e-6,
             qPrintable(QString::number(background.currentHue())));
    QVERIFY(dss::renderOverlayImage(renderer, overlay) != blueImage);
    QTest::qWait(200);
    changed.clear();
    QTest::qWait(200);
    QCOMPARE(changed.count(), 0);

    client.stop();
    core->terminate();
    QVERIFY(core->waitForFinished(10000));
}

int main(int argc, char **argv)
{
    // Ohne Fenster (Regel 9): Zeichnen auf QImage
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    TestEditorBackground test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_editorhintergrund.moc"
