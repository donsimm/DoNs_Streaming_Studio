// P16 B1: Farbrechnung der Hintergrund-Quelle ohne Qt Gui (CLAUDE.md Regel 9). Erwartete Werte aus
// den Beispielen von Ottosson (Tabelle XYZ → OKLab) und CSS Color 4 (Quellen in
// src/common/backgroundcolors.h), die übrigen von Hand nach Plan Abschnitt 5.2.

#include "backgroundcolors.h"

#include <QTest>

#include <cmath>

using namespace dss;

namespace {

bool near(double actual, double expected, double tolerance)
{
    return std::abs(actual - expected) <= tolerance;
}

void compareLab(const OkLab &actual, const OkLab &expected, double tolerance)
{
    QVERIFY2(near(actual.l, expected.l, tolerance) && near(actual.a, expected.a, tolerance)
                 && near(actual.b, expected.b, tolerance),
             qPrintable(QStringLiteral("erhalten %1 %2 %3, erwartet %4 %5 %6")
                            .arg(actual.l).arg(actual.a).arg(actual.b)
                            .arg(expected.l).arg(expected.a).arg(expected.b)));
}

void compareSrgb(const Srgb &actual, const Srgb &expected, double tolerance)
{
    QVERIFY2(near(actual.r, expected.r, tolerance) && near(actual.g, expected.g, tolerance)
                 && near(actual.b, expected.b, tolerance),
             qPrintable(QStringLiteral("erhalten %1 %2 %3, erwartet %4 %5 %6")
                            .arg(actual.r).arg(actual.g).arg(actual.b)
                            .arg(expected.r).arg(expected.g).arg(expected.b)));
}

// XYZ (D65) → sRGB mit Gamma, Kanäle auch ausserhalb 0 bis 1 (Matrix IEC 61966-2-1)
Srgb xyzToSrgb(double x, double y, double z)
{
    auto gamma = [](double c) {
        const double m = std::abs(c);
        return std::copysign(m <= 0.0031308 ? 12.92 * m : 1.055 * std::pow(m, 1 / 2.4) - 0.055, c);
    };
    return {gamma(3.2404542 * x - 1.5371385 * y - 0.4985314 * z),
            gamma(-0.9692660 * x + 1.8760108 * y + 0.0415560 * z),
            gamma(0.0556434 * x - 0.2040259 * y + 1.0572252 * z)};
}

} // namespace

class TestHintergrundfarbe : public QObject
{
    Q_OBJECT

private slots:
    void ottossonTable_data();
    void ottossonTable();
    void srgbPrimaries_data();
    void srgbPrimaries();
    void roundTrip();
    void cssColor4Example();
    void gamutInsideUnchanged();
    void gamutMapsOutside();
    void gamutLightnessLimits();
    void layerStopsShape();
    void layerStopsValues();
    void layerOpacities();
    void bar();
    void hueDeltaShorterArc();
    void easing();
    void transition();
};

void TestHintergrundfarbe::ottossonTable_data()
{
    QTest::addColumn<double>("x");
    QTest::addColumn<double>("y");
    QTest::addColumn<double>("z");
    QTest::addColumn<double>("l");
    QTest::addColumn<double>("a");
    QTest::addColumn<double>("b");
    // https://bottosson.github.io/posts/oklab/, «Table of example XYZ and Oklab pairs» (drei Stellen)
    QTest::newRow("weiss") << 0.950 << 1.000 << 1.089 << 1.000 << 0.000 << 0.000;
    QTest::newRow("x") << 1.000 << 0.000 << 0.000 << 0.450 << 1.236 << -0.019;
    QTest::newRow("y") << 0.000 << 1.000 << 0.000 << 0.922 << -0.671 << 0.263;
    QTest::newRow("z") << 0.000 << 0.000 << 1.000 << 0.153 << -1.415 << -0.449;
}

void TestHintergrundfarbe::ottossonTable()
{
    QFETCH(double, x);
    QFETCH(double, y);
    QFETCH(double, z);
    QFETCH(double, l);
    QFETCH(double, a);
    QFETCH(double, b);
    // Die Tabelle hat drei Stellen; die Matrix XYZ → sRGB ist nicht genau die von Ottosson
    compareLab(srgbToOkLab(xyzToSrgb(x, y, z)), {l, a, b}, 0.003);
}

void TestHintergrundfarbe::srgbPrimaries_data()
{
    QTest::addColumn<double>("r");
    QTest::addColumn<double>("g");
    QTest::addColumn<double>("b");
    QTest::addColumn<double>("l");
    QTest::addColumn<double>("c");
    QTest::addColumn<double>("h");
    // Grundfarben in OKLCH wie in CSS Color 4 (oklch(62.8% 0.2577 29.23) für Rot usw.)
    QTest::newRow("rot") << 1.0 << 0.0 << 0.0 << 0.62796 << 0.25768 << 29.234;
    QTest::newRow("gruen") << 0.0 << 1.0 << 0.0 << 0.86644 << 0.29483 << 142.495;
    QTest::newRow("blau") << 0.0 << 0.0 << 1.0 << 0.45201 << 0.31321 << 264.052;
}

void TestHintergrundfarbe::srgbPrimaries()
{
    QFETCH(double, r);
    QFETCH(double, g);
    QFETCH(double, b);
    QFETCH(double, l);
    QFETCH(double, c);
    QFETCH(double, h);
    const OkLch lch = okLabToOkLch(srgbToOkLab({r, g, b}));
    QVERIFY2(near(lch.l, l, 1e-4) && near(lch.c, c, 1e-4) && near(lch.h, h, 0.01),
             qPrintable(QStringLiteral("%1 %2 %3").arg(lch.l).arg(lch.c).arg(lch.h)));
}

void TestHintergrundfarbe::roundTrip()
{
    for (int r = 0; r <= 255; r += 51)
        for (int g = 0; g <= 255; g += 51)
            for (int b = 0; b <= 255; b += 51) {
                const Srgb color{r / 255.0, g / 255.0, b / 255.0};
                compareSrgb(okLabToSrgb(srgbToOkLab(color)), color, 1e-5);
                QCOMPARE(toRgb8(gamutMapToSrgb(okLabToOkLch(srgbToOkLab(color)))), (Rgb8{r, g, b}));
            }
    // Grau hat Chroma 0
    QVERIFY(okLabToOkLch(srgbToOkLab({0.5, 0.5, 0.5})).c < 1e-6);
}

void TestHintergrundfarbe::cssColor4Example()
{
    // CSS Color 4, Beispiel zu oklch(): oklch(40.101% 0.12332 21.555) = rgb(49.06% 13.87% 15.9%)
    compareSrgb(okLabToSrgb(okLchToOkLab({0.40101, 0.12332, 21.555})), {0.4906, 0.1387, 0.159}, 0.002);
}

void TestHintergrundfarbe::gamutInsideUnchanged()
{
    const OkLch inside{0.6, 0.05, 200};
    QVERIFY(inSrgbGamut(okLabToSrgb(okLchToOkLab(inside))));
    compareSrgb(gamutMapToSrgb(inside), okLabToSrgb(okLchToOkLab(inside)), 1e-9);
}

void TestHintergrundfarbe::gamutMapsOutside()
{
    // Farbtöne rund um den Kreis, Chroma weit ausserhalb von sRGB
    for (int hue = 0; hue < 360; hue += 15) {
        for (double lightness : {0.3, 0.55, 0.75, 0.88}) {
            const OkLch origin{lightness, 0.4, double(hue)};
            QVERIFY(!inSrgbGamut(okLabToSrgb(okLchToOkLab(origin))));
            const Srgb mapped = gamutMapToSrgb(origin);
            QVERIFY(inSrgbGamut(mapped));
            const OkLch result = okLabToOkLch(srgbToOkLab(mapped));
            const QString where = QStringLiteral("L %1 h %2: L %3 C %4 h %5")
                                      .arg(lightness).arg(hue).arg(result.l).arg(result.c).arg(result.h);
            // Helligkeit und Farbton bleiben bis auf das letzte Beschneiden: Abstand zur Farbe mit
            // derselben Chroma bei L und h des Ursprungs unter JND 0,02 (bei kleiner Chroma kann
            // sich der Farbton dadurch um etwa 10 Grad verschieben, gemessen L 0,3, h 45)
            QVERIFY2(near(result.l, lightness, 0.02), qPrintable(where));
            const OkLab target = okLchToOkLab({lightness, result.c, double(hue)});
            const OkLab actual = srgbToOkLab(mapped);
            QVERIFY2(std::hypot(actual.l - target.l, actual.a - target.a, actual.b - target.b) < 0.02 + 1e-9,
                     qPrintable(where));
            QVERIFY2(result.c < origin.c, qPrintable(where));
            // Chroma nicht unnötig gesenkt: etwas mehr Chroma liegt schon ausserhalb
            QVERIFY2(!inSrgbGamut(okLabToSrgb(okLchToOkLab({lightness, result.c + 0.03, double(hue)}))),
                     qPrintable(where));
        }
    }
}

void TestHintergrundfarbe::gamutLightnessLimits()
{
    compareSrgb(gamutMapToSrgb({1.0, 0.3, 120}), {1, 1, 1}, 0);
    compareSrgb(gamutMapToSrgb({1.2, 0.1, 10}), {1, 1, 1}, 0);
    compareSrgb(gamutMapToSrgb({0.0, 0.3, 120}), {0, 0, 0}, 0);
    compareSrgb(gamutMapToSrgb({-0.1, 0.1, 10}), {0, 0, 0}, 0);
}

void TestHintergrundfarbe::layerStopsShape()
{
    for (BackgroundLayer layer : {BackgroundLayer::Base, BackgroundLayer::Strong, BackgroundLayer::Glow}) {
        const QList<ColorStop> stops = layerStops(layer, 195, 150);
        QCOMPARE(stops.size(), kLayerStopCount);
        QCOMPARE(stops.first().position, 0.0);
        QCOMPARE(stops.at(8).position, kLayerMiddleStop);
        QCOMPARE(stops.last().position, 1.0);
        for (int i = 1; i < stops.size(); ++i)
            QVERIFY(stops.at(i).position > stops.at(i - 1).position);
        for (const ColorStop &stop : stops)
            QVERIFY(inSrgbGamut(stop.color));
    }
}

void TestHintergrundfarbe::layerStopsValues()
{
    // Grund bei s = 50 %: Chroma × 1; Enden und Mitte genau die Farben der Vorlage
    QList<ColorStop> stops = layerStops(BackgroundLayer::Base, 195, 50);
    compareSrgb(stops.first().color, gamutMapToSrgb({0.74, 0.17, 170}), 1e-9);
    compareSrgb(stops.at(8).color, gamutMapToSrgb({0.82, 0.16, 195}), 1e-9);
    compareSrgb(stops.last().color, gamutMapToSrgb({0.88, 0.13, 220}), 1e-9);

    // Grund bei s = 150 %: Chroma × 1,5
    stops = layerStops(BackgroundLayer::Base, 195, 150);
    compareSrgb(stops.at(8).color, gamutMapToSrgb({0.82, 0.24, 195}), 1e-9);

    // Kräftig: Chroma × 1,3, unabhängig von s
    stops = layerStops(BackgroundLayer::Strong, 10, 200);
    compareSrgb(stops.first().color, gamutMapToSrgb({0.62, 0.17 * 1.3, 345}), 1e-9);
    compareSrgb(stops.last().color, gamutMapToSrgb({0.74, 0.13 * 1.3, 35}), 1e-9);

    // Glow: Chroma × 1,2
    stops = layerStops(BackgroundLayer::Glow, 300, 100);
    compareSrgb(stops.at(8).color, gamutMapToSrgb({0.6, 0.16 * 1.2, 300}), 1e-9);

    // Zwischen zwei Stopps in OKLab gemischt: Stopp 4 ist die Mitte von 0 und 8
    stops = layerStops(BackgroundLayer::Base, 195, 50);
    const OkLab left = okLchToOkLab({0.74, 0.17, 170});
    const OkLab middle = okLchToOkLab({0.82, 0.16, 195});
    const OkLab half{(left.l + middle.l) / 2, (left.a + middle.a) / 2, (left.b + middle.b) / 2};
    QCOMPARE(stops.at(4).position, kLayerMiddleStop / 2);
    compareSrgb(stops.at(4).color, gamutMapToSrgb(okLabToOkLch(half)), 1e-9);
}

void TestHintergrundfarbe::layerOpacities()
{
    QCOMPARE(layerOpacity(BackgroundLayer::Base, 0, 20), 0.0);
    QCOMPARE(layerOpacity(BackgroundLayer::Base, 50, 20), 0.5);
    QCOMPARE(layerOpacity(BackgroundLayer::Base, 150, 20), 1.0);
    QCOMPARE(layerOpacity(BackgroundLayer::Strong, 100, 20), 0.0);
    QVERIFY(near(layerOpacity(BackgroundLayer::Strong, 150, 20), 0.175, 1e-12));
    QVERIFY(near(layerOpacity(BackgroundLayer::Strong, 200, 20), 0.35, 1e-12));
    QVERIFY(near(layerOpacity(BackgroundLayer::Glow, 50, 20), 0.036, 1e-12));
    QVERIFY(near(layerOpacity(BackgroundLayer::Glow, 200, 100), 0.36, 1e-12));
    QCOMPARE(layerOpacity(BackgroundLayer::Glow, 0, 100), 0.0);
}

void TestHintergrundfarbe::bar()
{
    const QList<ColorStop> stops = barStops();
    QCOMPARE(stops.size(), kBarStopCount);
    for (int i = 0; i < stops.size(); ++i) {
        QVERIFY(near(stops.at(i).position, i / 36.0, 1e-12));
        QVERIFY(inSrgbGamut(stops.at(i).color));
        compareSrgb(stops.at(i).color, gamutMapToSrgb({kBarLightness, kBarChroma, i * 10.0}), 1e-9);
    }
    QCOMPARE(toRgb8(stops.first().color), toRgb8(stops.last().color));
    compareSrgb(barColor(195), gamutMapToSrgb({0.75, 0.15, 195}), 1e-9);
    compareSrgb(barColor(-165), barColor(195), 1e-9);
}

void TestHintergrundfarbe::hueDeltaShorterArc()
{
    QCOMPARE(hueDelta(350, 10), 20.0);
    QCOMPARE(hueDelta(10, 350), -20.0);
    QCOMPARE(hueDelta(30, 90), 60.0);
    QCOMPARE(hueDelta(90, 30), -60.0);
    QCOMPARE(hueDelta(0, 180), 180.0);
    QCOMPARE(hueDelta(180, 0), 180.0);
    QCOMPARE(hueDelta(195, 195), 0.0);
    QCOMPARE(hueDelta(-10, 370), 20.0);
    QCOMPARE(normalizeHue(360), 0.0);
    QCOMPARE(normalizeHue(-30), 330.0);
    QCOMPARE(normalizeHue(725), 5.0);
}

void TestHintergrundfarbe::easing()
{
    QCOMPARE(easeInOutCubic(0), 0.0);
    QCOMPARE(easeInOutCubic(0.25), 0.0625);
    QCOMPARE(easeInOutCubic(0.5), 0.5);
    QCOMPARE(easeInOutCubic(0.75), 0.9375);
    QCOMPARE(easeInOutCubic(1), 1.0);
    QCOMPARE(easeInOutCubic(-1), 0.0);
    QCOMPARE(easeInOutCubic(2), 1.0);
    for (int i = 1; i <= 100; ++i)
        QVERIFY(easeInOutCubic(i / 100.0) >= easeInOutCubic((i - 1) / 100.0));
}

void TestHintergrundfarbe::transition()
{
    QCOMPARE(kHueTransitionMs, 4000);
    // Über 0/360: 350 → 10 fährt durch 0
    QCOMPARE(transitionHue(350, 10, 0), 350.0);
    QCOMPARE(transitionHue(350, 10, 1000), 351.25);
    QCOMPARE(transitionHue(350, 10, 2000), 0.0);
    QCOMPARE(transitionHue(350, 10, 3000), 8.75);
    QCOMPARE(transitionHue(350, 10, 4000), 10.0);
    QCOMPARE(transitionHue(350, 10, 9000), 10.0);
    QCOMPARE(transitionHue(10, 350, 2000), 0.0);
    // Ohne Umbruch
    QCOMPARE(transitionHue(100, 200, 2000), 150.0);
    QCOMPARE(transitionHue(200, 100, 1000), 193.75);
    QCOMPARE(transitionHue(100, 200, -5), 100.0);
}

QTEST_GUILESS_MAIN(TestHintergrundfarbe)
#include "tst_hintergrundfarbe.moc"
