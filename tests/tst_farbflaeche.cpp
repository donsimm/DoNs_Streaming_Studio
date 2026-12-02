// Geometrie der Farbfläche (P17 F1, Plan Abschnitte 5.1 und 5.3): Umriss, Öffnung, Randlinie mit
// begrenztem Radius und Rand, Punkt bei Bogenlänge (Ecken, gleichmässig in den Rundungen), Lichtpunkte
// des Lichtlaufs, und dieselben Werte aus web/farbflaeche.js in Qt WebEngine (K-06). Ohne Fenster
// (QT_QPA_PLATFORM offscreen, nur eine Seite ohne Ansicht).
// Quelle zu runJavaScript und Rückgabewerten: https://doc.qt.io/qt-6/qwebenginepage.html#runJavaScript
#include "colorarea.h"
#include "reglerstate.h"

#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTest>

#ifdef DSS_TEST_WEBENGINE
#include <QWebEnginePage>
#endif

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

constexpr double kEps = 1e-9;

bool near(double a, double b, double eps = kEps)
{
    return std::abs(a - b) < eps;
}

bool nearPoint(QPointF a, QPointF b, double eps = kEps)
{
    return near(a.x(), b.x(), eps) && near(a.y(), b.y(), eps);
}

// Fälle, gleich für C++ und JavaScript
struct GeometryCase
{
    double width;
    double height;
    dss::ColorAreaShape shape;
    int border;
    int radius;
};
const QList<GeometryCase> kGeometryCases = {
    {664, 384, dss::ColorAreaShape::Frame, 12, 16},    // Standard beim Hinzufügen
    {664, 384, dss::ColorAreaShape::Fill, 12, 16},
    {1280, 720, dss::ColorAreaShape::Frame, 40, 0},    // Ecken ohne Rundung
    {300, 101, dss::ColorAreaShape::Frame, 10, 2000},  // Radius begrenzt auf 50,5
    {200, 200, dss::ColorAreaShape::Frame, 500, 30},   // Rand begrenzt: keine Öffnung
    {200, 120, dss::ColorAreaShape::Frame, 20, 10},    // Radius kleiner als Rand
    {7, 3, dss::ColorAreaShape::Fill, 1, 1},           // sehr klein
    {0, 50, dss::ColorAreaShape::Frame, 12, 16},       // leer
    {3000, 2000, dss::ColorAreaShape::Frame, 12, 100}, // Schweif auf 1200 begrenzt
};
const QList<double> kArcs = {0, 1, 100, 319.5, 330, 345.7, 600, 1000, 1500, 1999, -5, -1234.5, 1e5};
const QList<double> kPhases = {0, 0.1, 0.25, 0.5, 0.999};

QString shapeName(dss::ColorAreaShape shape)
{
    return dss::colorAreaShapeName(shape);
}

QJsonArray boxJson(const dss::RoundedBox &b)
{
    return {b.x, b.y, b.width, b.height, b.radius};
}

// Alle Werte eines Falls als flache Liste von Zahlen (C++)
QJsonArray caseCpp(const GeometryCase &c)
{
    const dss::ColorAreaGeometry g = dss::colorAreaGeometry(c.width, c.height, c.shape, c.border, c.radius);
    QJsonArray out;
    for (const QJsonValue &v : boxJson(g.outer))
        out.append(v);
    for (const QJsonValue &v : boxJson(g.opening))
        out.append(v);
    out.append(g.hasOpening ? 1 : 0);
    for (const QJsonValue &v : boxJson(g.line))
        out.append(v);
    out.append(g.border);
    out.append(dss::roundedBoxPerimeter(g.outer));
    out.append(dss::roundedBoxPerimeter(g.line));
    for (double s : kArcs) {
        const QPointF p = dss::roundedBoxPoint(g.line, s);
        out.append(p.x());
        out.append(p.y());
    }
    for (double phase : kPhases) {
        const QList<dss::ColorAreaLight> lights = dss::colorAreaLights(g, phase);
        out.append(double(lights.size()));
        for (const dss::ColorAreaLight &l : lights) {
            out.append(l.x);
            out.append(l.y);
            out.append(l.radius);
            out.append(l.opacity);
        }
    }
    return out;
}

// Dasselbe als Programm für die Seite
QString caseJs(const GeometryCase &c)
{
    const auto num = [](double v) { return QString::number(v, 'g', 17); };
    QString arcs;
    for (double s : kArcs)
        arcs += num(s) + QLatin1Char(',');
    QString phases;
    for (double p : kPhases)
        phases += num(p) + QLatin1Char(',');
    return QStringLiteral(
               "(() => { const G = window.dssColorArea.geometry;"
               " const g = G.colorAreaGeometry(%1, %2, '%3', %4, %5);"
               " const box = (b) => [b.x, b.y, b.width, b.height, b.radius];"
               " const out = [...box(g.outer), ...box(g.opening), g.hasOpening ? 1 : 0, ...box(g.line),"
               " g.border, G.roundedBoxPerimeter(g.outer), G.roundedBoxPerimeter(g.line)];"
               " for (const s of [%6]) { const p = G.roundedBoxPoint(g.line, s); out.push(p.x, p.y); }"
               " for (const ph of [%7]) { const l = G.colorAreaLights(g, ph); out.push(l.length);"
               " for (const q of l) out.push(q.x, q.y, q.radius, q.opacity); }"
               " return JSON.stringify(out); })()")
        .arg(num(c.width), num(c.height), shapeName(c.shape))
        .arg(c.border)
        .arg(c.radius)
        .arg(arcs, phases);
}

} // namespace

class TestFarbflaeche : public QObject
{
    Q_OBJECT

private slots:
    void constants();
    void frameAndFill();
    void radiusAndBorderLimited();
    void corners();
    void arcEvenInCorners();
    void lights();
    void lightsLimited();
    void javaScriptMatches();
};

void TestFarbflaeche::constants()
{
    QCOMPARE(dss::kColorAreaGlowMargin, 24);
    QCOMPARE(dss::kOrbitMs, qint64(6000));
    QCOMPARE(dss::kColorAreaTailShare, 0.3);
    QCOMPARE(dss::kColorAreaGlowSigma, 8.0);
}

void TestFarbflaeche::frameAndFill()
{
    // Standard: 664 × 384, Rand 12, Radius 16 → Öffnung 640 × 360 mit Radius 4
    const dss::ColorAreaGeometry frame = dss::colorAreaGeometry(664, 384, dss::ColorAreaShape::Frame, 12, 16);
    QCOMPARE(frame.outer, (dss::RoundedBox{0, 0, 664, 384, 16}));
    QVERIFY(frame.hasOpening);
    QCOMPARE(frame.opening, (dss::RoundedBox{12, 12, 640, 360, 4}));
    QCOMPARE(frame.line, (dss::RoundedBox{6, 6, 652, 372, 10}));
    QCOMPARE(frame.border, 12.0);

    // Fläche: Randlinie ist der Umriss, keine Öffnung; der Rand bleibt für den Strich des Grundscheins
    const dss::ColorAreaGeometry fill = dss::colorAreaGeometry(664, 384, dss::ColorAreaShape::Fill, 12, 16);
    QCOMPARE(fill.outer, frame.outer);
    QVERIFY(!fill.hasOpening);
    QVERIFY(fill.opening.isEmpty());
    QCOMPARE(fill.line, fill.outer);
    QCOMPARE(fill.border, 12.0);

    // Radius kleiner als Rand: Öffnung mit spitzen Ecken
    const dss::ColorAreaGeometry sharp = dss::colorAreaGeometry(200, 120, dss::ColorAreaShape::Frame, 20, 10);
    QCOMPARE(sharp.opening, (dss::RoundedBox{20, 20, 160, 80, 0}));
    QCOMPARE(sharp.line, (dss::RoundedBox{10, 10, 180, 100, 0}));
}

void TestFarbflaeche::radiusAndBorderLimited()
{
    // Radius höchstens die halbe kürzere Seite
    const dss::ColorAreaGeometry g = dss::colorAreaGeometry(300, 101, dss::ColorAreaShape::Frame, 10, 2000);
    QCOMPARE(g.outer.radius, 50.5);
    QCOMPARE(g.opening, (dss::RoundedBox{10, 10, 280, 81, 40.5}));
    QCOMPARE(g.line.radius, 45.5);
    // Umfang einer Stadionform: Geraden oben und unten, zwei Halbkreise
    QVERIFY(near(dss::roundedBoxPerimeter(g.outer), 2 * (300 - 101) + std::numbers::pi * 101));

    // Rand höchstens die halbe kürzere Seite: Öffnung leer, Randlinie mitten im Rahmen
    const dss::ColorAreaGeometry full = dss::colorAreaGeometry(200, 200, dss::ColorAreaShape::Frame, 500, 30);
    QCOMPARE(full.border, 100.0);
    QVERIFY(full.opening.isEmpty());
    QCOMPARE(full.line, (dss::RoundedBox{50, 50, 100, 100, 0}));

    // Leerer Kasten: kein Umfang, keine Lichtpunkte
    const dss::ColorAreaGeometry empty = dss::colorAreaGeometry(0, 50, dss::ColorAreaShape::Frame, 12, 16);
    QCOMPARE(dss::roundedBoxPerimeter(empty.line), 0.0);
    QVERIFY(dss::colorAreaLights(empty, 0.5).isEmpty());
}

void TestFarbflaeche::corners()
{
    // Ohne Rundung: s = 0 links oben, dann im Uhrzeigersinn rechts oben, rechts unten, links unten
    const dss::RoundedBox box{10, 20, 100, 50, 0};
    QCOMPARE(dss::roundedBoxPerimeter(box), 300.0);
    QCOMPARE(dss::roundedBoxPoint(box, 0), QPointF(10, 20));
    QCOMPARE(dss::roundedBoxPoint(box, 40), QPointF(50, 20));
    QCOMPARE(dss::roundedBoxPoint(box, 100), QPointF(110, 20));
    QCOMPARE(dss::roundedBoxPoint(box, 125), QPointF(110, 45));
    QCOMPARE(dss::roundedBoxPoint(box, 150), QPointF(110, 70));
    QCOMPARE(dss::roundedBoxPoint(box, 250), QPointF(10, 70));
    QCOMPARE(dss::roundedBoxPoint(box, 275), QPointF(10, 45));
    // modulo Umfang, auch rückwärts
    QCOMPARE(dss::roundedBoxPoint(box, 300), QPointF(10, 20));
    QCOMPARE(dss::roundedBoxPoint(box, 340), QPointF(50, 20));
    QCOMPARE(dss::roundedBoxPoint(box, -25), QPointF(10, 45));

    // Mit Rundung: Anfang am linken Ende der oberen Geraden, Ecken als Viertelkreise
    const dss::RoundedBox round{0, 0, 100, 60, 10};
    const double q = std::numbers::pi * 10 / 2;
    QCOMPARE(dss::roundedBoxPoint(round, 0), QPointF(10, 0));
    QVERIFY(nearPoint(dss::roundedBoxPoint(round, 80), QPointF(90, 0)));
    QVERIFY(nearPoint(dss::roundedBoxPoint(round, 80 + q), QPointF(100, 10)));
    QVERIFY(nearPoint(dss::roundedBoxPoint(round, 80 + q + 40), QPointF(100, 50)));
    QVERIFY(nearPoint(dss::roundedBoxPoint(round, 80 + 2 * q + 40), QPointF(90, 60)));
    QVERIFY(nearPoint(dss::roundedBoxPoint(round, 160 + 2 * q + 40), QPointF(10, 60)));
    QVERIFY(nearPoint(dss::roundedBoxPoint(round, 160 + 3 * q + 40), QPointF(0, 50)));
    QVERIFY(nearPoint(dss::roundedBoxPoint(round, 160 + 3 * q + 80), QPointF(0, 10)));
    // Mitte der Ecke rechts oben: 45° auf dem Kreis um (90, 10)
    const double d = 10 / std::numbers::sqrt2;
    QVERIFY(nearPoint(dss::roundedBoxPoint(round, 80 + q / 2), QPointF(90 + d, 10 - d)));
    QVERIFY(near(dss::roundedBoxPerimeter(round), 240 + 4 * q));
}

void TestFarbflaeche::arcEvenInCorners()
{
    // Gleiche Schritte der Bogenlänge geben überall gleich lange Sehnen: auf den Geraden genau den
    // Schritt, in den Ecken 2 r sin(Schritt / 2 r); jeder Punkt liegt auf dem Umriss.
    const dss::RoundedBox box{0, 0, 300, 101, 50.5};
    const double perimeter = dss::roundedBoxPerimeter(box);
    const double step = 3;
    const double cornerChord = 2 * box.radius * std::sin(step / (2 * box.radius));
    QPointF last = dss::roundedBoxPoint(box, 0);
    int inCorner = 0;
    for (double s = step; s <= perimeter; s += step) {
        const QPointF p = dss::roundedBoxPoint(box, s);
        const double chord = std::hypot(p.x() - last.x(), p.y() - last.y());
        // Sehne zwischen Gerade und Ecke liegt zwischen beiden Werten
        QVERIFY2(chord <= step + 1e-9 && chord >= cornerChord - 1e-9,
                 qPrintable(QStringLiteral("s %1: Sehne %2").arg(s).arg(chord)));
        // Abstand zur Mitte der nächsten Ecke: in der Rundung genau r
        const double cx = std::clamp(p.x(), box.radius, box.width - box.radius);
        const double cy = std::clamp(p.y(), box.radius, box.height - box.radius);
        const double dist = std::hypot(p.x() - cx, p.y() - cy);
        if (p.x() != cx) {
            QVERIFY2(near(dist, box.radius, 1e-9), qPrintable(QStringLiteral("s %1: Abstand %2").arg(s).arg(dist)));
            inCorner += near(chord, cornerChord, 1e-9);
        } else {
            QVERIFY(near(p.y(), 0, 1e-9) || near(p.y(), box.height, 1e-9));
        }
        last = p;
    }
    QVERIFY(inCorner > 90); // zwei Halbkreise von je ~159 px
}

void TestFarbflaeche::lights()
{
    const dss::ColorAreaGeometry g = dss::colorAreaGeometry(664, 384, dss::ColorAreaShape::Frame, 12, 16);
    const double perimeter = dss::roundedBoxPerimeter(g.line);
    const double tail = perimeter * 0.3;
    const QList<dss::ColorAreaLight> lights = dss::colorAreaLights(g, 0);
    QCOMPARE(int(lights.size()), int(std::floor(tail / 3)) + 1);
    // Kopf zuletzt, bei Phase 0 am linken Ende der oberen Geraden der Randlinie
    const dss::ColorAreaLight &head = lights.last();
    QCOMPARE(QPointF(head.x, head.y), QPointF(16, 6));
    QCOMPARE(head.opacity, 0.35);
    QCOMPARE(head.radius, 6 + 14.0);
    // Schweif dahinter gegen den Uhrzeigersinn: der nächste Punkt liegt in der Ecke links oben
    const dss::ColorAreaLight &second = lights[lights.size() - 2];
    QVERIFY(second.x < 16 && second.y > 6);
    // Deckkraft fällt mit (1 − u)² gegen das Schweifende
    for (qsizetype i = 1; i < lights.size(); ++i)
        QVERIFY(lights[i].opacity > lights[i - 1].opacity);
    const double uLast = (lights.size() - 1) * 3 / tail;
    QVERIFY(near(lights.first().opacity, 0.35 * (1 - uLast) * (1 - uLast)));

    // Phase 0,25: Kopf nach einem Viertel des Umfangs, im Uhrzeigersinn
    // (Gerade oben 632 px lang, Umfang der Randlinie gut 2030 px: noch auf der oberen Geraden)
    const QList<dss::ColorAreaLight> quarter = dss::colorAreaLights(g, 0.25);
    QVERIFY(nearPoint(QPointF(quarter.last().x, quarter.last().y), QPointF(16 + perimeter / 4, 6)));

    // Fläche: Lichtlauf auf dem Umriss
    const dss::ColorAreaGeometry fill = dss::colorAreaGeometry(664, 384, dss::ColorAreaShape::Fill, 12, 16);
    const QList<dss::ColorAreaLight> onOuter = dss::colorAreaLights(fill, 0);
    QCOMPARE(QPointF(onOuter.last().x, onOuter.last().y), QPointF(16, 0));
}

void TestFarbflaeche::lightsLimited()
{
    // Grosser Rahmen: Schweif auf 1200 px begrenzt, höchstens 400 Punkte
    const dss::ColorAreaGeometry g = dss::colorAreaGeometry(3000, 2000, dss::ColorAreaShape::Frame, 12, 100);
    const QList<dss::ColorAreaLight> lights = dss::colorAreaLights(g, 0.5);
    QCOMPARE(int(lights.size()), 400);
    QVERIFY(near(lights.first().opacity, 0.35 * std::pow(1 - 399 * 3 / 1200.0, 2)));
    // sehr klein: mindestens der Kopf
    const dss::ColorAreaGeometry tiny = dss::colorAreaGeometry(7, 3, dss::ColorAreaShape::Fill, 1, 1);
    const QList<dss::ColorAreaLight> few = dss::colorAreaLights(tiny, 0);
    QVERIFY(!few.isEmpty());
    QCOMPARE(few.last().opacity, 0.35);
}

void TestFarbflaeche::javaScriptMatches()
{
#ifndef DSS_TEST_WEBENGINE
    QSKIP("ohne Qt WebEngine gebaut");
#else
    QWebEnginePage page;
    QSignalSpy loaded(&page, &QWebEnginePage::loadFinished);
    page.setHtml(QStringLiteral("<!doctype html><html><body></body></html>"));
    QVERIFY(loaded.wait(20000));
    QVERIFY(loaded.first().first().toBool());

    const auto js = [&page](const QString &code) {
        QVariant result;
        bool done = false;
        page.runJavaScript(code, [&](const QVariant &v) {
            result = v;
            done = true;
        });
        static_cast<void>(QTest::qWaitFor([&] { return done; }, 10000));
        return result;
    };
    QFile file(QStringLiteral(DSS_WEB_DIR "/farbflaeche.js"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(js(QString::fromUtf8(file.readAll()) + QStringLiteral("\ntrue")).toBool(), true);

    // Konstanten
    const QJsonArray constants = QJsonDocument::fromJson(
        js(QStringLiteral("(() => { const G = window.dssColorArea.geometry; return JSON.stringify("
                          "[G.kColorAreaGlowMargin, G.kColorAreaTailShare, G.kColorAreaTailMax,"
                          " G.kColorAreaGlowSigma, G.kColorAreaGlowOpacity, G.kColorAreaLightSpacing,"
                          " G.kColorAreaLightMax, G.kColorAreaLightExtra, G.kColorAreaLightOpacity]); })()"))
            .toString().toUtf8()).array();
    const QList<double> cppConstants = {double(dss::kColorAreaGlowMargin), dss::kColorAreaTailShare,
                                        dss::kColorAreaTailMax, dss::kColorAreaGlowSigma,
                                        dss::kColorAreaGlowOpacity, dss::kColorAreaLightSpacing,
                                        double(dss::kColorAreaLightMax), dss::kColorAreaLightExtra,
                                        dss::kColorAreaLightOpacity};
    QCOMPARE(constants.size(), cppConstants.size());
    for (qsizetype i = 0; i < cppConstants.size(); ++i)
        QCOMPARE(constants[i].toDouble(), cppConstants[i]);

    for (qsizetype n = 0; n < kGeometryCases.size(); ++n) {
        const QJsonArray expected = caseCpp(kGeometryCases[n]);
        const QJsonArray actual = QJsonDocument::fromJson(js(caseJs(kGeometryCases[n])).toString().toUtf8()).array();
        QVERIFY2(actual.size() == expected.size(),
                 qPrintable(QStringLiteral("Fall %1: C++ %2 Werte, Seite %3").arg(n).arg(expected.size()).arg(actual.size())));
        for (qsizetype i = 0; i < expected.size(); ++i)
            QVERIFY2(near(expected[i].toDouble(), actual[i].toDouble()),
                     qPrintable(QStringLiteral("Fall %1, Wert %2: C++ %3, Seite %4")
                                    .arg(n).arg(i).arg(expected[i].toDouble(), 0, 'g', 17)
                                    .arg(actual[i].toDouble(), 0, 'g', 17)));
    }
#endif
}

int main(int argc, char *argv[])
{
    // Qt WebEngine verlangt geteilte OpenGL-Kontexte vor der Anwendung
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QGuiApplication app(argc, argv);
    TestFarbflaeche test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_farbflaeche.moc"
