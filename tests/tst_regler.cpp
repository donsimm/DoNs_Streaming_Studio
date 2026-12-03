// Gemeinsame Rechnung des Reglers (P17 G3, Plan Abschnitt 3.4), ohne Kern: Formeln für den Durchlauf
// («Automatisch»), Farbstufe und Lichtlauf mit Rand 0/360, ReglerState in allen Modi (P17b-1: «Fest»), und dieselben
// Werte aus web/regler.js in Qt WebEngine (K-06: gleiche Formeln in beiden Zeichnern). Die Seite
// lädt wie overlay.html erst hintergrund.js, dann regler.js. Ohne Fenster (QT_QPA_PLATFORM
// offscreen, nur eine Seite ohne Ansicht).
// Quelle zu runJavaScript und Rückgabewerten: https://doc.qt.io/qt-6/qwebenginepage.html#runJavaScript
#include "backgroundcolors.h"
#include "protocol.h"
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

#include <cmath>
#include <functional>

namespace {

constexpr double kEps = 1e-9;

bool near(double a, double b)
{
    return std::abs(a - b) < kEps;
}

// Fälle der Formeln, gleich für C++ und JavaScript
struct HueCase
{
    double anchor;
    qint64 elapsed;
    qint64 cycle;
};
const QList<HueCase> kHueCases = {
    {195, 0, 300000},     {195, 75000, 300000}, {350, 10000, 60000}, {0, 60000, 60000},
    {359.9, 1, 60000},    {10, -5000, 60000},   {120, 5000, 0},      {-30, 0, 60000},
    {720.25, 0, 60000},   {359.5, 30000, 60000}, {200, 599999, 600000},
};
const QList<double> kStepCases = {0, 0.25, 0.5, 0.74, 1, 195.5, 12.3456, 359.49, 359.5, 359.99};
const QList<double> kOrbitCases = {0, 1500, 5999, 6000, 12345.5, -1500, -6000, 1e12 + 123};

// Ablauf eines Zustands: Schritte zu festen Zeitpunkten der ersetzten Uhr, je Abfrage hue, stepHue
// (seit P17b-3 immer eine Zahl), orbitPhase und running. Der C++-Teil und das Programm für die Seite
// entstehen aus derselben Liste.
struct Step
{
    qint64 at;
    QString js;                                     // Aufruf an window.dssRegler, leer = Abfrage
    std::function<void(dss::ReglerState &)> apply;  // gleicher Aufruf in C++
};

// P17 B1: Nachricht color_vote mit den Feldern des Durchlaufs (Schnittstelle 24); die Seite bekommt in
// «event: hue» dieselben Felder
dss::ColorVoteInfo coreMessage(dss::ReglerMode mode, double hue, double fromHue, qint64 elapsedMs,
                               std::optional<double> anchorHue, qint64 anchorElapsedMs, qint64 cycleMs, qint64 clockMs)
{
    dss::ColorVoteInfo info;
    info.hue = hue;
    info.fromHue = fromHue;
    info.transitionMs = dss::kHueTransitionMs;
    info.elapsedMs = elapsedMs;
    info.mode = mode;
    info.anchorHue = anchorHue;
    info.anchorElapsedMs = anchorElapsedMs;
    info.cycleMs = cycleMs;
    info.clockMs = clockMs;
    return info;
}

// P17b-1: Nachricht im Modus «Fest» (Schnittstelle 25) mit dem Übergang zum festen Farbton
dss::ColorVoteInfo fixedMessage(double fixedHue, double fixedFromHue, qint64 fixedElapsedMs, qint64 clockMs)
{
    dss::ColorVoteInfo info = coreMessage(dss::ReglerMode::Fixed, 80, 80, 4000, std::nullopt, 0, 300000, clockMs);
    info.fixedHue = fixedHue;
    info.fixedFromHue = fixedFromHue;
    info.fixedElapsedMs = fixedElapsedMs;
    return info;
}

// P17b-3: «Kanalpunkte» ohne Stimme (Schnittstelle 26): es gilt der feste Farbton
dss::ColorVoteInfo pointsWithoutVote(double fixedHue, double fixedFromHue, qint64 fixedElapsedMs, qint64 clockMs)
{
    dss::ColorVoteInfo info = fixedMessage(fixedHue, fixedFromHue, fixedElapsedMs, clockMs);
    info.mode = dss::ReglerMode::Points;
    info.hue.reset();
    return info;
}

// C++: ReglerState::setFromCore; Seite: dssRegler.setFromCore mit der geschriebenen Nachricht
Step fromCore(qint64 at, const dss::ColorVoteInfo &info)
{
    const QByteArray json = QJsonDocument(dss::colorVoteMessage(info)).toJson(QJsonDocument::Compact);
    return {at, QStringLiteral("setFromCore(%1)").arg(QString::fromUtf8(json)),
            [info](dss::ReglerState &r) { r.setFromCore(info); }};
}

QList<Step> scenario()
{
    using dss::ReglerMode;
    using dss::ReglerState;
    return {
        {0, {}, {}},
        {1000, QStringLiteral("setVote(10, 350, 1000)"), [](ReglerState &r) { r.setVote(10.0, 350, 1000); }},
        {1000, {}, {}},
        {2000, {}, {}},
        {4500, {}, {}},
        {4600, QStringLiteral("setVote(120, 120, 0)"), [](ReglerState &r) { r.setVote(120.0, 120, 0); }},
        {4600, {}, {}},
        {5000, QStringLiteral("setMode('auto', 30, 2000, 60000)"),
         [](ReglerState &r) { r.setMode(ReglerMode::Auto, 30, 2000, 60000); }},
        {5000, {}, {}},
        {5100, {}, {}},
        {5177, {}, {}},
        {30000, {}, {}},
        {7000, QStringLiteral("setCoreClock(123456)"), [](ReglerState &r) { r.setCoreClock(123456); }},
        {7000, {}, {}},
        {10000, {}, {}},
        {11000, QStringLiteral("setMode('auto', 359.8, 0, 120000)"),
         [](ReglerState &r) { r.setMode(ReglerMode::Auto, 359.8, 0, 120000); }},
        {11000, {}, {}},
        {11100, {}, {}},
        {12000, QStringLiteral("setMode('points')"), [](ReglerState &r) { r.setMode(ReglerMode::Points); }},
        {12000, {}, {}},
        {13000, QStringLiteral("setVote(null, 0, 0)"), [](ReglerState &r) { r.setVote(std::nullopt, 0, 0); }},
        {13000, {}, {}},
        // P17b-3: «Kanalpunkte» ohne Stimme: Übergang zum festen Farbton
        {13100, QStringLiteral("setFixed(60, 195, 0)"), [](ReglerState &r) { r.setFixed(60, 195, 0); }},
        {13100, {}, {}},
        {13600, {}, {}},
        // P17 B1: ganze Nachricht des Kerns (color_vote bzw. «event: hue»), Durchlauf über den Rand
        fromCore(14000, coreMessage(ReglerMode::Auto, 200, 100, 500, 350, 1000, 60000, 5000)),
        {14000, {}, {}},
        {15000, {}, {}},
        {20000, {}, {}},
        fromCore(21000, coreMessage(ReglerMode::Points, 40, 300, 1000, std::nullopt, 0, 120000, 7000)),
        {21000, {}, {}},
        {22000, {}, {}},
        {30000, {}, {}},
        // P17b-1: Modus «Fest»: Übergang über den Rand, danach still; neuer Farbton; ganze Nachricht
        {31000, QStringLiteral("setMode('fixed')"), [](ReglerState &r) { r.setMode(ReglerMode::Fixed); }},
        {31000, QStringLiteral("setFixed(10.5, 340, 500)"), [](ReglerState &r) { r.setFixed(10.5, 340, 500); }},
        {31000, {}, {}},
        {32000, {}, {}},
        {33333, {}, {}},
        {40000, {}, {}},
        {40000, QStringLiteral("setFixed(200, 200, 0)"), [](ReglerState &r) { r.setFixed(200, 200, 0); }},
        {40000, {}, {}},
        fromCore(41000, fixedMessage(359.5, 120.5, 3000, 9000)),
        {41000, {}, {}},
        {41500, {}, {}},
        {42000, {}, {}},
        {50000, {}, {}},
        // zurück auf Kanalpunkte: wieder die Stimme (80)
        fromCore(51000, coreMessage(ReglerMode::Points, 80, 359.5, 0, std::nullopt, 0, 300000, 9000)),
        {51000, {}, {}},
        {53000, {}, {}},
        {56000, {}, {}},
        // P17b-3: ganze Nachricht «Kanalpunkte» ohne Stimme, Übergang über den Rand
        fromCore(57000, pointsWithoutVote(5, 300, 1000, 9000)),
        {57000, {}, {}},
        {58000, {}, {}},
        {61000, {}, {}},
    };
}

// Ergebnis je Abfrage: [hue, stepHue, orbitPhase, running]
QJsonArray runCpp()
{
    qint64 now = 0;
    dss::ReglerState r;
    r.setClock([&now] { return now; });
    QJsonArray out;
    for (const Step &s : scenario()) {
        now = s.at;
        if (s.apply) {
            s.apply(r);
            continue;
        }
        out.append(QJsonArray{r.hue(now), r.stepHue(now), r.orbitPhase(now), r.running(now)});
    }
    return out;
}

QString jsProgram()
{
    QString p = QStringLiteral("(() => { let t = 0; const R = window.dssRegler; R.setClock(() => t);"
                               " const out = [];");
    for (const Step &s : scenario()) {
        p += QStringLiteral(" t = %1;").arg(s.at);
        if (!s.js.isEmpty())
            p += QStringLiteral(" R.%1;").arg(s.js);
        else
            p += QStringLiteral(" out.push([R.hue(t), R.stepHue(t), R.orbitPhase(t), R.running(t)]);");
    }
    return p + QStringLiteral(" return JSON.stringify(out); })()");
}

bool sameValue(const QJsonValue &a, const QJsonValue &b)
{
    if (a.isDouble() && b.isDouble())
        return near(a.toDouble(), b.toDouble());
    return a == b;
}

} // namespace

class TestRegler : public QObject
{
    Q_OBJECT

private slots:
    void cycleHue();
    void step();
    void orbit();
    void pointsMode();
    void autoMode();
    void fixedMode();
    void orbitFollowsCoreClock();
    void fromCore();
    void javaScriptMatches();
};

// P17 B1: setFromCore übernimmt Stimme, Modus mit Anker und Uhr des Kerns aus einer Nachricht
void TestRegler::fromCore()
{
    qint64 now = 10000;
    dss::ReglerState r;
    r.setClock([&now] { return now; });
    r.setFromCore(coreMessage(dss::ReglerMode::Auto, 200, 100, 500, 350, 1000, 60000, 4500));
    QCOMPARE(r.mode(), dss::ReglerMode::Auto);
    QVERIFY(near(r.hue(now), 356));            // Anker 350, 1 s alt, 6° je Sekunde
    now += 2000;
    QVERIFY(near(r.hue(now), 8));              // über den Rand
    QVERIFY(near(r.orbitPhase(now), 0.0833333333333333)); // 4500 + 2000 = 6500 → 500 von 6000
    r.setFromCore(coreMessage(dss::ReglerMode::Points, 40, 300, 1000, std::nullopt, 0, 60000, 0));
    QCOMPARE(r.mode(), dss::ReglerMode::Points);
    QVERIFY(near(r.hue(now), dss::transitionHue(300, 40, 1000)));
    QVERIFY(r.running(now));
    now += dss::kHueTransitionMs;
    QVERIFY(near(r.hue(now), 40));
}

void TestRegler::cycleHue()
{
    // eine Runde in cycleMs; Rand 0/360 ohne Sprung (360 wird 0)
    QCOMPARE(dss::reglerHue(195, 0, 300000), 195.0);
    QCOMPARE(dss::reglerHue(195, 75000, 300000), 285.0);
    QCOMPARE(dss::reglerHue(350, 10000, 60000), 50.0);
    QCOMPARE(dss::reglerHue(0, 60000, 60000), 0.0);
    QCOMPARE(dss::reglerHue(359.5, 30000, 60000), 179.5);
    QVERIFY(near(dss::reglerHue(359.9, 1, 60000), 359.906));
    QCOMPARE(dss::reglerHue(-30, 0, 60000), 330.0);
    QCOMPARE(dss::reglerHue(720.25, 0, 60000), 0.25);
    // ohne Runde: Anker
    QCOMPARE(dss::reglerHue(120, 5000, 0), 120.0);
    // immer 0 bis unter 360
    for (const HueCase &c : kHueCases) {
        const double h = dss::reglerHue(c.anchor, c.elapsed, c.cycle);
        QVERIFY2(h >= 0 && h < 360, qPrintable(QString::number(h)));
    }
}

void TestRegler::step()
{
    QCOMPARE(dss::reglerStep(0), 0.0);
    QCOMPARE(dss::reglerStep(0.25), 0.0);
    QCOMPARE(dss::reglerStep(0.5), 0.5);
    QCOMPARE(dss::reglerStep(0.74), 0.5);
    QCOMPARE(dss::reglerStep(195.5), 195.5);
    QCOMPARE(dss::reglerStep(12.3456), 12.0);
    QCOMPARE(dss::reglerStep(359.49), 359.0);
    QCOMPARE(dss::reglerStep(359.99), 359.5); // nie 360
    // 5 min je Runde: 1,2° je Sekunde, also 2,4 Stufen je Sekunde (Plan 3.4)
    int changes = 0;
    double last = dss::reglerStep(dss::reglerHue(0, 0, 300000));
    for (qint64 ms = 0; ms <= 10000; ms += 10) {
        const double s = dss::reglerStep(dss::reglerHue(0, ms, 300000));
        changes += s != last;
        last = s;
    }
    QCOMPARE(changes, 24);
}

void TestRegler::orbit()
{
    QCOMPARE(dss::reglerOrbitPhase(0), 0.0);
    QCOMPARE(dss::reglerOrbitPhase(1500), 0.25);
    QCOMPARE(dss::reglerOrbitPhase(6000), 0.0);
    QCOMPARE(dss::reglerOrbitPhase(9000), 0.5);
    QCOMPARE(dss::reglerOrbitPhase(-1500), 0.75);
    for (double ms : kOrbitCases) {
        const double p = dss::reglerOrbitPhase(ms);
        QVERIFY2(p >= 0 && p < 1, qPrintable(QString::number(p)));
    }
}

void TestRegler::pointsMode()
{
    qint64 now = 1000;
    dss::ReglerState r;
    r.setClock([&now] { return now; });
    QCOMPARE(r.mode(), dss::ReglerMode::Points);
    // P17b-3: ohne Stimme der feste Farbton (Standard 195), mit Übergang dorthin
    QCOMPARE(r.hue(now), dss::kColorAreaDefaultHue);
    QCOMPARE(r.stepHue(now), dss::kColorAreaDefaultHue);
    QVERIFY(!r.running(now));
    r.setFixed(60, 195, 1000);
    QVERIFY(r.running(now));
    QCOMPARE(r.hue(now), dss::transitionHue(195, 60, 1000));
    QCOMPARE(r.stepHue(now), r.hue(now));
    now += 3000;
    QVERIFY(!r.running(now));
    QCOMPARE(r.hue(now), 60.0);

    // Übergang 350 → 10 über 0/360, beim Empfang 1 s alt; stepHue ohne Stufen
    r.setVote(10.0, 350, 1000);
    QVERIFY(r.running(now));
    QCOMPARE(r.hue(now), dss::transitionHue(350, 10, 1000));
    QCOMPARE(r.stepHue(now), r.hue(now));
    now += 1000; // Mitte
    QVERIFY(near(r.hue(now), 0) || near(r.hue(now), 360));
    now += 2000; // Ende
    QVERIFY(!r.running(now));
    QCOMPARE(r.hue(now), 10.0);

    // gleicher Start und gleiches Ziel: nichts läuft
    r.setVote(40.0, 40, 0);
    QVERIFY(!r.running(now));
    QCOMPARE(r.hue(now), 40.0);

    // Mit Stimme zählt der feste Farbton nicht; ohne Stimme (zurückgesetzt) wieder er
    r.setFixed(250, 250, 0);
    QCOMPARE(r.hue(now), 40.0);
    r.setVote(std::nullopt, 0, 0);
    QCOMPARE(r.hue(now), 250.0);
}

void TestRegler::autoMode()
{
    qint64 now = 0;
    dss::ReglerState r;
    r.setClock([&now] { return now; });
    r.setVote(100.0, 100, 0); // Stimme zählt im Durchlauf nicht
    r.setMode(dss::ReglerMode::Auto, 359.8, 0, 120000); // 3° je Sekunde
    QCOMPARE(r.mode(), dss::ReglerMode::Auto);
    QVERIFY(r.running(now));
    QCOMPARE(r.hue(now), 359.8);
    QCOMPARE(r.stepHue(now), 359.5);
    now = 100; // 0,3° weiter: über den Rand
    QVERIFY(near(r.hue(now), 0.1));
    QCOMPARE(r.stepHue(now), 0.0);
    now = 200;
    QVERIFY(near(r.hue(now), 0.4));
    QCOMPARE(r.stepHue(now), 0.0);
    now = 300;
    QVERIFY(near(r.hue(now), 0.7));
    QCOMPARE(r.stepHue(now), 0.5);

    // Anker beim Empfang schon 10 s alt
    r.setMode(dss::ReglerMode::Auto, 30, 10000, 60000);
    QCOMPARE(r.hue(now), 90.0);

    // ohne Runde läuft nichts
    r.setMode(dss::ReglerMode::Auto, 30, 0, 0);
    QVERIFY(!r.running(now));
    QCOMPARE(r.hue(now), 30.0);

    // zurück auf Kanalpunkte: wieder die Stimme
    r.setMode(dss::ReglerMode::Points);
    QCOMPARE(r.hue(now), 100.0);
    QVERIFY(!r.running(now));
}

// P17b-1: Modus «Fest»: hue = stepHue = fester Farbton, Übergang 4 s dorthin auf dem kürzesten Weg,
// danach läuft nichts; die Stimme zählt nicht
void TestRegler::fixedMode()
{
    qint64 now = 0;
    dss::ReglerState r;
    r.setClock([&now] { return now; });
    r.setVote(100.0, 100, 0);
    r.setMode(dss::ReglerMode::Fixed);
    QCOMPARE(r.mode(), dss::ReglerMode::Fixed);
    // ohne setFixed: Standard 195, still
    QCOMPARE(r.hue(now), dss::kColorAreaDefaultHue);
    QVERIFY(!r.running(now));
    // Übergang 350 → 10.5 über den Rand, beim Empfang 1 s alt; stepHue ohne Stufen
    r.setFixed(10.5, 350, 1000);
    QVERIFY(r.running(now));
    QCOMPARE(r.hue(now), dss::transitionHue(350, 10.5, 1000));
    QCOMPARE(r.stepHue(now), r.hue(now));
    now += 3000;
    QVERIFY(!r.running(now));
    QCOMPARE(r.hue(now), 10.5);
    QCOMPARE(r.stepHue(now), 10.5);
    now += 600000; // steht still
    QCOMPARE(r.hue(now), 10.5);
    QVERIFY(!r.running(now));
    // ganze Nachricht
    r.setFromCore(fixedMessage(359.5, 359.5, 0, 0));
    QCOMPARE(r.hue(now), 359.5);
    QVERIFY(!r.running(now));
    // zurück auf Kanalpunkte: wieder die Stimme aus der Nachricht
    r.setMode(dss::ReglerMode::Points);
    QCOMPARE(r.hue(now), 80.0);
}

void TestRegler::orbitFollowsCoreClock()
{
    qint64 now = 5000;
    dss::ReglerState r;
    r.setClock([&now] { return now; });
    r.setCoreClock(4500); // Kern sendet bei 4500 ms seiner Uhr, Empfang bei 5000
    QCOMPARE(r.orbitPhase(now), 0.75);
    now += 1500;
    QCOMPARE(r.orbitPhase(now), 0.0);
    now += 3000;
    QCOMPARE(r.orbitPhase(now), 0.5);
}

void TestRegler::javaScriptMatches()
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
    for (const char *name : {"hintergrund.js", "regler.js"}) {
        QFile file(QStringLiteral(DSS_WEB_DIR "/") + QLatin1String(name));
        QVERIFY2(file.open(QIODevice::ReadOnly), name);
        QCOMPARE(js(QString::fromUtf8(file.readAll()) + QStringLiteral("\ntrue")).toBool(), true);
    }
    QCOMPARE(js(QStringLiteral("typeof window.dssRegler.hue")).toString(), QStringLiteral("function"));

    // Formeln
    QJsonArray cpp;
    QString program = QStringLiteral("(() => { const F = window.dssRegler.formulas; return JSON.stringify([");
    for (const HueCase &c : kHueCases) {
        cpp.append(dss::reglerHue(c.anchor, c.elapsed, c.cycle));
        program += QStringLiteral("F.reglerHue(%1, %2, %3),").arg(c.anchor, 0, 'g', 17).arg(c.elapsed).arg(c.cycle);
    }
    for (double h : kStepCases) {
        cpp.append(dss::reglerStep(h));
        program += QStringLiteral("F.reglerStep(%1),").arg(h, 0, 'g', 17);
    }
    for (double ms : kOrbitCases) {
        cpp.append(dss::reglerOrbitPhase(ms));
        program += QStringLiteral("F.reglerOrbitPhase(%1),").arg(ms, 0, 'g', 17);
    }
    program.chop(1);
    program += QStringLiteral("]); })()");
    const QJsonArray page1 = QJsonDocument::fromJson(js(program).toString().toUtf8()).array();
    QCOMPARE(page1.size(), cpp.size());
    for (qsizetype i = 0; i < cpp.size(); ++i)
        QVERIFY2(sameValue(cpp[i], page1[i]),
                 qPrintable(QStringLiteral("Formel %1: C++ %2, Seite %3").arg(i).arg(cpp[i].toDouble(), 0, 'g', 17)
                                .arg(page1[i].toDouble(), 0, 'g', 17)));

    // Ablauf eines Zustands
    const QJsonArray expected = runCpp();
    const QJsonArray actual = QJsonDocument::fromJson(js(jsProgram()).toString().toUtf8()).array();
    QCOMPARE(actual.size(), expected.size());
    for (qsizetype i = 0; i < expected.size(); ++i) {
        const QJsonArray e = expected[i].toArray();
        const QJsonArray a = actual[i].toArray();
        QCOMPARE(a.size(), e.size());
        for (qsizetype k = 0; k < e.size(); ++k)
            QVERIFY2(sameValue(e[k], a[k]),
                     qPrintable(QStringLiteral("Abfrage %1, Wert %2: C++ %3, Seite %4")
                                    .arg(i).arg(k)
                                    .arg(QString::fromUtf8(QJsonDocument(e).toJson(QJsonDocument::Compact)),
                                         QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact)))));
    }
#endif
}

int main(int argc, char *argv[])
{
    // Qt WebEngine verlangt geteilte OpenGL-Kontexte vor der Anwendung
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QGuiApplication app(argc, argv);
    TestRegler test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_regler.moc"
