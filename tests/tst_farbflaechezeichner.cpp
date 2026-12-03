// Zeichner der Farbfläche im Editor (P17 F2, Plan Abschnitte 5.1 bis 5.3), ohne Fenster: Pixel an
// festen Stellen (Fläche, Rahmen mit durchsichtiger Öffnung, Ecken, Glow ausserhalb des Kastens,
// Öffnung auch mit Glow frei, Kopf des Lichtlaufs bei Phase 0,25), Farbe aus dem Regler, Takt nur
// mit Glow, Lichtlauf gedreht und verkleinert (P17 N2), höchstens ein changed() je 33 ms aus
// SourceRenderer (P17 N2) und Zeit je Bild für Rahmen 1280 x 720 und
// 1296 x 744 mit Glow, auch verkleinert wie in der Leinwand.
#include "colorarea.h"
#include "colorarearenderer.h"
#include "overlayimage.h"
#include "sourcerenderer.h"

#include <QElapsedTimer>
#include <QEventLoop>
#include <QPainter>
#include <QSignalSpy>
#include <QTest>

#include <cmath>

namespace {

constexpr int kPad = 40; // Rand des Testbildes um den Kasten (grösser als kColorAreaGlowMargin)

dss::Source colorArea(dss::ColorAreaShape shape, bool glow, int width = dss::kColorAreaDefaultWidth,
                      int height = dss::kColorAreaDefaultHeight, int border = 12, int radius = 16)
{
    dss::Source s;
    s.id = QUuid::createUuid();
    s.kind = dss::SourceKind::ColorArea;
    s.width = width;
    s.height = height;
    s.colorArea.shape = shape;
    s.colorArea.border = border;
    s.colorArea.radius = radius;
    s.colorArea.glow = glow;
    return s;
}

// Bild des Kastens mit kPad Rand ringsum; Lage (x, y) im Kasten ist Pixel (x + kPad, y + kPad)
QImage draw(const ColorAreaRenderer &renderer, const dss::Source &source)
{
    QImage image(source.width + 2 * kPad, source.height + 2 * kPad, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.translate(kPad, kPad);
    renderer.paint(&p, source);
    return image;
}

QRgb at(const QImage &image, double x, double y)
{
    return image.pixel(int(std::floor(x)) + kPad, int(std::floor(y)) + kPad);
}

bool near(QRgb a, const QColor &b, int tolerance = 1)
{
    return std::abs(qRed(a) - b.red()) <= tolerance && std::abs(qGreen(a) - b.green()) <= tolerance
           && std::abs(qBlue(a) - b.blue()) <= tolerance && qAlpha(a) == 255;
}

// Uhr fest bei 0; die Phase des Lichtlaufs kommt aus der Uhr des Kerns (clock_ms)
void fixPhase(ColorAreaRenderer *renderer, dss::ReglerState *regler, double phase)
{
    regler->setClock([] { return qint64(0); });
    regler->setCoreClock(qint64(std::lround(phase * dss::kOrbitMs)));
    renderer->setRegler(regler);
}

} // namespace

class TestColorAreaRenderer : public QObject
{
    Q_OBJECT

private slots:
    void fillWithoutRadius();
    void frameOpeningTransparent();
    void cornerRadius();
    void hueFromRegler();
    void glowOutsideBoxOpeningFree();
    void headAtQuarterPhase();
    void lightsTransformed();
    void tickOnlyWithGlow();
    void sourceRendererGatesFrames();
    void frameTime_data();
    void frameTime();
};

void TestColorAreaRenderer::fillWithoutRadius()
{
    ColorAreaRenderer renderer;
    const dss::Source s = colorArea(dss::ColorAreaShape::Fill, false, 200, 100, 12, 0);
    const QImage image = draw(renderer, s);
    const QColor color = ColorAreaRenderer::areaColor(dss::kColorAreaDefaultHue);
    QVERIFY(near(at(image, 100, 50), color));
    QVERIFY(near(at(image, 0, 0), color));       // ohne Radius bis in die Ecke
    QVERIFY(near(at(image, 199, 99), color));
    QCOMPARE(qAlpha(at(image, -1, 50)), 0);      // ohne Glow nichts ausserhalb
    QCOMPARE(qAlpha(at(image, 100, 100)), 0);
}

void TestColorAreaRenderer::frameOpeningTransparent()
{
    ColorAreaRenderer renderer;
    const dss::Source s = colorArea(dss::ColorAreaShape::Frame, false);
    const QImage image = draw(renderer, s);
    const QColor color = ColorAreaRenderer::areaColor(dss::kColorAreaDefaultHue);
    // Rand 12: Pixel 0 bis 11 farbig, ab 12 die Öffnung
    QVERIFY(near(at(image, 6, 192), color));
    QVERIFY(near(at(image, 11, 192), color));
    QVERIFY(near(at(image, 332, 372), color));
    QCOMPARE(qAlpha(at(image, 12, 192)), 0);
    QCOMPARE(qAlpha(at(image, 332, 192)), 0);
    QCOMPARE(qAlpha(at(image, 640, 360)), 0);
    QCOMPARE(qAlpha(at(image, 651, 371)), 255); // innere Ecke mit Radius 16 − 12 = 4
}

void TestColorAreaRenderer::cornerRadius()
{
    ColorAreaRenderer renderer;
    // Radius 16: Ecke durchsichtig; Radius grösser als die halbe Seite: Kreis bei quadratischem Kasten
    const QImage rounded = draw(renderer, colorArea(dss::ColorAreaShape::Fill, false, 100, 100, 12, 16));
    QCOMPARE(qAlpha(at(rounded, 0, 0)), 0);
    QCOMPARE(qAlpha(at(rounded, 99, 99)), 0);
    QCOMPARE(qAlpha(at(rounded, 16, 0)), 255);
    const QImage circle = draw(renderer, colorArea(dss::ColorAreaShape::Fill, false, 100, 100, 12, 2000));
    QCOMPARE(qAlpha(at(circle, 10, 10)), 0); // ausserhalb des Kreises (Abstand zur Mitte 55,9)
    QCOMPARE(qAlpha(at(circle, 50, 2)), 255); // Zeile 0 liegt am geglätteten Rand des Kreises
    QCOMPARE(qAlpha(at(circle, 50, 50)), 255);
}

void TestColorAreaRenderer::hueFromRegler()
{
    ColorAreaRenderer renderer;
    dss::ReglerState regler;
    regler.setClock([] { return qint64(100000); });
    regler.setVote(30, 30, 100000); // Übergang längst fertig
    renderer.setRegler(&regler);
    QCOMPARE(renderer.currentHue(), 30.0);
    const QImage image = draw(renderer, colorArea(dss::ColorAreaShape::Fill, false, 64, 64, 12, 0));
    QVERIFY(near(at(image, 32, 32), ColorAreaRenderer::areaColor(30)));
    QVERIFY(!near(at(image, 32, 32), ColorAreaRenderer::areaColor(dss::kColorAreaDefaultHue), 20));
}

void TestColorAreaRenderer::glowOutsideBoxOpeningFree()
{
    ColorAreaRenderer renderer;
    dss::ReglerState regler;
    fixPhase(&renderer, &regler, 0.25); // Kopf auf der oberen Geraden, links und unten nur Grundschein
    const dss::Source s = colorArea(dss::ColorAreaShape::Frame, true);
    const QImage image = draw(renderer, s);
    // Grundschein ausserhalb des Kastens: 8 px links neben der Mitte der linken Seite sichtbar,
    // in der Farbe des Reglers (vormultipliziert, darum nur das Verhältnis der Kanäle)
    const QRgb outside = at(image, -8, 192);
    QVERIFY2(qAlpha(outside) > 10, qPrintable(QString::number(qAlpha(outside))));
    const QColor color = ColorAreaRenderer::areaColor(dss::kColorAreaDefaultHue);
    const double scale = qAlpha(outside) / 255.0;
    QVERIFY(std::abs(qBlue(outside) - color.blue() * scale) <= 2);
    QVERIFY(std::abs(qRed(outside) - color.red() * scale) <= 2);
    // Nicht weiter als kColorAreaGlowMargin
    QCOMPARE(qAlpha(at(image, -dss::kColorAreaGlowMargin - 1, 192)), 0);
    // Öffnung frei, auch direkt am inneren Rand und unter dem Kopf des Lichtlaufs
    QCOMPARE(qAlpha(at(image, 12, 192)), 0);
    QCOMPARE(qAlpha(at(image, 332, 192)), 0);
    const dss::ColorAreaLight head = dss::colorAreaLights(
        dss::colorAreaGeometry(s.width, s.height, s.colorArea.shape, s.colorArea.border, s.colorArea.radius),
        0.25).constLast();
    QCOMPARE(qAlpha(at(image, head.x, 12)), 0);
    QCOMPARE(qAlpha(at(image, head.x, 20)), 0);
}

void TestColorAreaRenderer::headAtQuarterPhase()
{
    const dss::Source s = colorArea(dss::ColorAreaShape::Frame, true);
    const dss::ColorAreaGeometry g =
        dss::colorAreaGeometry(s.width, s.height, s.colorArea.shape, s.colorArea.border, s.colorArea.radius);
    const dss::ColorAreaLight head = dss::colorAreaLights(g, 0.25).constLast();
    // Notiz F1: beim Standardrahmen liegt der Kopf bei x = 16 + Umfang/4, y = 6
    QCOMPARE(head.x, 16 + dss::roundedBoxPerimeter(g.line) / 4);
    QCOMPARE(head.y, 6.0);

    ColorAreaRenderer renderer;
    dss::ReglerState regler;
    fixPhase(&renderer, &regler, 0.25);
    const QImage withHead = draw(renderer, s);
    fixPhase(&renderer, &regler, 0.75); // Kopf auf der unteren Geraden
    const QImage without = draw(renderer, s);
    // 8 px über dem Kasten beim Kopf: der Lichtpunkt macht es deutlich heller als nur der Grundschein
    const QRgb lit = at(withHead, head.x, -8);
    const QRgb plain = at(without, head.x, -8);
    QVERIFY2(qAlpha(lit) > qAlpha(plain) + 30,
             qPrintable(QStringLiteral("%1 %2").arg(qAlpha(lit)).arg(qAlpha(plain))));
    // Vor dem Kopf (im Uhrzeigersinn 60 px weiter) kein Lichtlauf, nur der Grundschein
    QCOMPARE(qAlpha(at(withHead, head.x + 60, -8)), qAlpha(at(without, head.x + 60, -8)));
    // Im Rahmen ist der Kopf heller als die Fläche (aufgehellte Farbe darüber)
    const QRgb frameLit = at(withHead, head.x, 6);
    const QRgb framePlain = at(without, head.x, 6);
    QVERIFY(qGray(frameLit) > qGray(framePlain) + 10);
}

void TestColorAreaRenderer::lightsTransformed()
{
    // P17 N2: Lichtlauf in Gerätepixeln; gedreht, gespiegelt und verkleinert liegt der Kopf am
    // umgerechneten Ort, die Öffnung bleibt frei
    const dss::Source s = colorArea(dss::ColorAreaShape::Frame, true);
    const dss::ColorAreaLight head = dss::colorAreaLights(
        dss::colorAreaGeometry(s.width, s.height, s.colorArea.shape, s.colorArea.border, s.colorArea.radius),
        0.25).constLast();
    QTransform transform; // Kasten samt Glow in x 8 … 392, y 8 … 672
    transform.translate(20, 20);
    transform.rotate(90);
    transform.scale(0.5, -0.5);
    const auto pixel = [&](const QPointF &point) {
        const QPointF mapped = transform.map(point);
        return QPoint(int(std::floor(mapped.x())), int(std::floor(mapped.y())));
    };
    const auto drawTransformed = [&](double phase) {
        ColorAreaRenderer renderer;
        dss::ReglerState regler;
        fixPhase(&renderer, &regler, phase);
        QImage image(400, 700, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.setTransform(transform);
        renderer.paint(&p, s);
        return image;
    };
    const QImage withHead = drawTransformed(0.25);
    const QImage without = drawTransformed(0.75);
    const QPoint lit = pixel(QPointF(head.x, -8));
    QVERIFY2(qAlpha(withHead.pixel(lit)) > qAlpha(without.pixel(lit)) + 30,
             qPrintable(QStringLiteral("%1 %2").arg(qAlpha(withHead.pixel(lit))).arg(qAlpha(without.pixel(lit)))));
    const QPoint ahead = pixel(QPointF(head.x + 60, -8));
    QCOMPARE(qAlpha(withHead.pixel(ahead)), qAlpha(without.pixel(ahead)));
    for (const QPointF &inOpening : {QPointF(head.x, 16), QPointF(head.x, 24), QPointF(332, 192)})
        QCOMPARE(qAlpha(withHead.pixel(pixel(inOpening))), 0);
}

void TestColorAreaRenderer::tickOnlyWithGlow()
{
    ColorAreaRenderer renderer;
    QSignalSpy spy(&renderer, &ColorAreaRenderer::changed);
    draw(renderer, colorArea(dss::ColorAreaShape::Frame, false));
    QTest::qWait(150);
    QCOMPARE(spy.count(), 0); // ohne Glow und ohne Lauf des Reglers kein Takt

    // Mit Glow: jedes changed() führt zu einem neuen Bild, das den nächsten Takt stellt
    const dss::Source glow = colorArea(dss::ColorAreaShape::Frame, true);
    connect(&renderer, &ColorAreaRenderer::changed, this, [&] { draw(renderer, glow); });
    draw(renderer, glow);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 3, 1000);
    disconnect(&renderer, &ColorAreaRenderer::changed, this, nullptr);
    // Ohne neues Bild mit Glow bleibt der Takt nach einem letzten changed() stehen
    QTest::qWait(100);
    const int count = spy.count();
    QTest::qWait(150);
    QCOMPARE(spy.count(), count);
}

void TestColorAreaRenderer::sourceRendererGatesFrames()
{
    // P17 N2: Hintergrund im Durchlauf und Farbfläche mit Glow haben je einen Takt von 33 ms mit
    // eigener Phase. SourceRenderer meldet zusammen höchstens ein changed() je 33 ms (vorher bis zu
    // zwei je Takt), und beide laufen weiter.
    SourceRenderer renderer;
    renderer.regler().setMode(dss::ReglerMode::Auto, 195, 0, 60000);
    renderer.backgroundRenderer().setRegler(&renderer.regler()); // Takt des Hintergrunds stellen
    dss::Overlay overlay;
    overlay.id = QUuid::createUuid();
    overlay.width = 640;
    overlay.height = 360;
    dss::Source background;
    background.id = QUuid::createUuid();
    background.kind = dss::SourceKind::Background;
    background.width = 640;
    background.height = 360;
    background.background.hueMode = dss::HueMode::Vote;
    overlay.sources.append(background);
    dss::Source frame = colorArea(dss::ColorAreaShape::Frame, true, 320, 180);
    frame.x = 100;
    frame.y = 100;
    overlay.sources.append(frame);
    renderer.setOverlay(&overlay);
    QSignalSpy spy(&renderer, &SourceRenderer::changed);
    QSignalSpy backgroundSpy(&renderer.backgroundRenderer(), &BackgroundRenderer::changed);
    QSignalSpy areaSpy(&renderer.colorAreaRenderer(), &ColorAreaRenderer::changed);
    // Wie die Leinwand: jedes changed() führt zu einem Bild
    connect(&renderer, &SourceRenderer::changed, this, [&] { dss::renderOverlayImage(renderer, overlay); });
    // Eigene Schleife statt QTest::qWait: diese schläft zwischen den Durchgängen bis 10 ms und
    // verzögert so jeden einmaligen Takt
    const auto run = [](int ms) {
        QEventLoop loop;
        QTimer::singleShot(ms, Qt::PreciseTimer, &loop, &QEventLoop::quit);
        loop.exec();
    };
    dss::renderOverlayImage(renderer, overlay);
    run(200); // Takte eingeschwungen
    const int before = spy.count();
    const int backgroundBefore = backgroundSpy.count();
    const int areaBefore = areaSpy.count();
    QElapsedTimer timer;
    timer.start();
    run(1000);
    const double seconds = timer.elapsed() / 1000.0;
    const double perSecond = (spy.count() - before) / seconds;
    const double backgroundPerSecond = (backgroundSpy.count() - backgroundBefore) / seconds;
    const double areaPerSecond = (areaSpy.count() - areaBefore) / seconds;
    qInfo("je Sekunde: SourceRenderer %.1f, Hintergrund %.1f, Farbfläche %.1f changed()", perSecond,
          backgroundPerSecond, areaPerSecond);
    QVERIFY2(backgroundPerSecond >= 20, "Takt des Hintergrunds läuft nicht");
    // Die Farbfläche stellt ihren Takt erst im nächsten Bild neu; gebündelt meldet sie etwa in jedem
    // zweiten Bild (gemessen 15 bis 16 je Sekunde, 2026-12-03). Hier nur: der Takt läuft.
    QVERIFY2(areaPerSecond >= 8, "Takt der Farbfläche läuft nicht");
    QVERIFY2(perSecond <= 31.5, qPrintable(QString::number(perSecond)));
    QVERIFY2(perSecond >= 20, qPrintable(QString::number(perSecond)));
    disconnect(&renderer, &SourceRenderer::changed, this, nullptr);
}

void TestColorAreaRenderer::frameTime_data()
{
    QTest::addColumn<int>("width");
    QTest::addColumn<int>("height");
    QTest::addColumn<double>("scale");
    QTest::newRow("1280x720") << 1280 << 720 << 1.0;
    // Rahmen Kamera aus scripts/vorfuehrung.sh (Prüfstufe P17, Punkt 153)
    QTest::newRow("1296x744") << 1296 << 744 << 1.0;
    // P17 N2: wie in der Leinwand der Lastprobe (Overlay 1920 x 1080 in 475 x 267)
    QTest::newRow("1296x744 Leinwand") << 1296 << 744 << 267.0 / 1080;
}

void TestColorAreaRenderer::frameTime()
{
    // Zeit je Bild (Plan F2): Rahmen mit Glow in einem Overlay 1920 x 1080, wechselnde Phase;
    // das erste Bild rechnet die Maske des Grundscheins, danach kommt sie aus dem Zwischenspeicher.
    // Verkleinert mit SmoothPixmapTransform wie SourceRenderer in der Leinwand.
    QFETCH(int, width);
    QFETCH(int, height);
    QFETCH(double, scale);
    ColorAreaRenderer renderer;
    dss::ReglerState regler;
    qint64 now = 0;
    regler.setClock([&now] { return now; });
    renderer.setRegler(&regler);
    const dss::Source s = colorArea(dss::ColorAreaShape::Frame, true, width, height);
    QImage canvas(int(std::ceil(1920 * scale)), int(std::ceil(1080 * scale)), QImage::Format_ARGB32_Premultiplied);
    const auto frame = [&] {
        canvas.fill(Qt::transparent);
        QPainter p(&canvas);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.scale(scale, scale);
        p.translate(320, 180);
        renderer.paint(&p, s);
    };
    QElapsedTimer timer;
    timer.start();
    frame();
    const double first = timer.nsecsElapsed() / 1e6;
    constexpr int kFrames = 60;
    timer.restart();
    for (int i = 0; i < kFrames; ++i) {
        now += 33;
        frame();
    }
    const double perFrame = timer.nsecsElapsed() / 1e6 / kFrames;
    qInfo("Farbfläche %dx%d mit Glow, Massstab %.3f: erstes Bild %.1f ms, danach %.2f ms je Bild (%d Bilder)",
          width, height, scale, first, perFrame, kFrames);
    QVERIFY2(perFrame < 33, "langsamer als der Takt von 33 ms");
}

QTEST_GUILESS_MAIN(TestColorAreaRenderer)
#include "tst_farbflaechezeichner.moc"
