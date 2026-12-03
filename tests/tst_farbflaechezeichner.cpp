// Zeichner der Farbfläche im Editor (P17 F2, Plan Abschnitte 5.1 bis 5.3), ohne Fenster: Pixel an
// festen Stellen (Fläche, Rahmen mit durchsichtiger Öffnung, Ecken, Glow ausserhalb des Kastens,
// Öffnung auch mit Glow frei, Kopf des Lichtlaufs bei Phase 0,25), Farbe aus dem Regler, Takt nur
// mit Glow und Zeit je Bild für Rahmen 1280 x 720 und 1296 x 744 mit Glow.
#include "colorarea.h"
#include "colorarearenderer.h"

#include <QElapsedTimer>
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
    void tickOnlyWithGlow();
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

void TestColorAreaRenderer::frameTime_data()
{
    QTest::addColumn<int>("width");
    QTest::addColumn<int>("height");
    QTest::newRow("1280x720") << 1280 << 720;
    // Rahmen Kamera aus scripts/vorfuehrung.sh (Prüfstufe P17, Punkt 153)
    QTest::newRow("1296x744") << 1296 << 744;
}

void TestColorAreaRenderer::frameTime()
{
    // Zeit je Bild (Plan F2): Rahmen mit Glow in einem Overlay 1920 x 1080, wechselnde Phase;
    // das erste Bild rechnet die Maske des Grundscheins, danach kommt sie aus dem Zwischenspeicher
    QFETCH(int, width);
    QFETCH(int, height);
    ColorAreaRenderer renderer;
    dss::ReglerState regler;
    qint64 now = 0;
    regler.setClock([&now] { return now; });
    renderer.setRegler(&regler);
    const dss::Source s = colorArea(dss::ColorAreaShape::Frame, true, width, height);
    QImage canvas(1920, 1080, QImage::Format_ARGB32_Premultiplied);
    const auto frame = [&] {
        canvas.fill(Qt::transparent);
        QPainter p(&canvas);
        p.setRenderHint(QPainter::Antialiasing);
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
    qInfo("Farbfläche %dx%d mit Glow: erstes Bild %.1f ms, danach %.2f ms je Bild (%d Bilder)", width,
          height, first, perFrame, kFrames);
    QVERIFY2(perFrame < 33, "langsamer als der Takt von 33 ms");
}

QTEST_GUILESS_MAIN(TestColorAreaRenderer)
#include "tst_farbflaechezeichner.moc"
