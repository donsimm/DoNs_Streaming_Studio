// Zeichner der Hintergrund-Quelle im Editor (P16 B3, Plan Abschnitt 5.2), ohne Fenster: Pixel an
// festen Stellen gegen die Formeln aus Compositing Level 1 (overlay, hard-light, screen mit
// Deckkraft) und die Stopps aus backgroundcolors.h.
// Quellen: https://www.w3.org/TR/compositing-1/ (Mischformeln, «simple alpha compositing»),
// https://www.w3.org/TR/css-images-3/#linear-gradients (Verlaufslinie),
// https://www.w3.org/TR/css-backgrounds-3/#background-size («cover»).
//
// Testbilder entstehen im Speicher (kein ffmpeg nötig): bild 64 x 36 mit senkrechten Bändern
// rot, grün, grau 100, weiss (je 16 px); Maske «Wellen» 64 x 36 mit waagrechten Bändern Alpha 0,
// 128, 255 (je 12 px); Maske «Glow» 32 x 18, links Alpha 0, rechts 255. Grau statt Blau, weil
// overlay reine Kanäle (0 und 1) nicht ändert. Im Kasten 128 x 72 wird alles verdoppelt.
#include "backgroundcolors.h"
#include "backgroundrenderer.h"

#include <QElapsedTimer>
#include <QPainter>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>

namespace {

constexpr int kBoxW = 128;
constexpr int kBoxH = 72;

QImage testImage()
{
    QImage image(64, 36, QImage::Format_RGB32);
    const QColor bands[4] = {QColor(255, 0, 0), QColor(0, 255, 0), QColor(100, 100, 100),
                             QColor(255, 255, 255)};
    for (int i = 0; i < 4; ++i) {
        QPainter p(&image);
        p.fillRect(i * 16, 0, 16, 36, bands[i]);
    }
    return image;
}

QImage testWaves()
{
    QImage mask(64, 36, QImage::Format_ARGB32);
    const int alpha[3] = {0, 128, 255};
    for (int y = 0; y < 36; ++y)
        for (int x = 0; x < 64; ++x)
            mask.setPixel(x, y, qRgba(255, 255, 255, alpha[y / 12]));
    return mask;
}

QImage testGlow()
{
    QImage mask(32, 18, QImage::Format_ARGB32);
    for (int y = 0; y < 18; ++y)
        for (int x = 0; x < 32; ++x)
            mask.setPixel(x, y, qRgba(255, 255, 255, x < 16 ? 0 : 255));
    return mask;
}

dss::Source backgroundSource(int saturation, int glow, int hue = 195, bool bar = false)
{
    dss::Source s;
    s.id = QUuid::createUuid();
    s.kind = dss::SourceKind::Background;
    s.width = kBoxW;
    s.height = kBoxH;
    s.background.hueMode = dss::HueMode::Fixed;
    s.background.hue = hue;
    s.background.saturation = saturation;
    s.background.glow = glow;
    s.background.bar = bar;
    return s;
}

struct Rgb
{
    double r, g, b;
};

Rgb fromQColor(const QColor &c)
{
    return {c.redF(), c.greenF(), c.blueF()};
}

Rgb fromSrgb(const dss::Srgb &c)
{
    return {c.r, c.g, c.b};
}

Rgb pixel(const QImage &image, int x, int y)
{
    return fromQColor(QColor::fromRgba(image.pixel(x, y)));
}

// Farbe eines Verlaufs an einer Stelle 0 bis 1, Stopps linear in sRGB gemischt wie QGradient
Rgb stopsAt(const QList<dss::ColorStop> &stops, double t)
{
    t = std::clamp(t, 0.0, 1.0);
    for (qsizetype i = 1; i < stops.size(); ++i) {
        if (t <= stops[i].position) {
            const dss::ColorStop &a = stops[i - 1];
            const dss::ColorStop &b = stops[i];
            const double f = (t - a.position) / (b.position - a.position);
            return {a.color.r + (b.color.r - a.color.r) * f, a.color.g + (b.color.g - a.color.g) * f,
                    a.color.b + (b.color.b - a.color.b) * f};
        }
    }
    return fromSrgb(stops.last().color);
}

// Stelle auf der Verlaufslinie von linear-gradient(60deg) für die Mitte des Pixels (x, y)
double gradientPosition(int x, int y)
{
    const double a = 60 * M_PI / 180;
    const double dx = std::sin(a), dy = -std::cos(a);
    const double length = std::abs(kBoxW * dx) + std::abs(kBoxH * dy);
    const double px = x + 0.5 - kBoxW / 2.0, py = y + 0.5 - kBoxH / 2.0;
    return (px * dx + py * dy) / length + 0.5;
}

Rgb layerColor(dss::BackgroundLayer layer, int saturation, int x, int y, double hue = 195)
{
    return stopsAt(dss::layerStops(layer, hue, saturation), gradientPosition(x, y));
}

double multiply(double b, double s) { return b * s; }
double screen(double b, double s) { return b + s - b * s; }
double hardLight(double b, double s) { return s <= 0.5 ? multiply(b, 2 * s) : screen(b, 2 * s - 1); }
double overlay(double b, double s) { return hardLight(s, b); }

// Cr = (1 − a) · Cb + a · B(Cb, Cs) bei undurchsichtigem Grund
template<typename Blend>
Rgb composite(const Rgb &b, const Rgb &s, double a, Blend blend)
{
    auto one = [&](double cb, double cs) { return (1 - a) * cb + a * blend(cb, cs); };
    return {one(b.r, s.r), one(b.g, s.g), one(b.b, s.b)};
}

void comparePixel(const Rgb &actual, const Rgb &expected, double tolerance, const char *where)
{
    const double d = std::max({std::abs(actual.r - expected.r), std::abs(actual.g - expected.g),
                               std::abs(actual.b - expected.b)}) * 255;
    if (d > tolerance + 0.01) // 0,01: Rundung von QColor (float)
        QFAIL(qPrintable(QStringLiteral("%1: ist (%2, %3, %4), erwartet (%5, %6, %7)")
                             .arg(QString::fromUtf8(where))
                             .arg(actual.r * 255, 0, 'f', 1).arg(actual.g * 255, 0, 'f', 1)
                             .arg(actual.b * 255, 0, 'f', 1).arg(expected.r * 255, 0, 'f', 1)
                             .arg(expected.g * 255, 0, 'f', 1).arg(expected.b * 255, 0, 'f', 1)));
}

const Rgb kRed{1, 0, 0};
const Rgb kGray{100 / 255.0, 100 / 255.0, 100 / 255.0};
const Rgb kWhite{1, 1, 1};
const Rgb kBase{0x0d / 255.0, 0x0b / 255.0, 0x0a / 255.0};

} // namespace

class TestBackgroundRenderer : public QObject
{
    Q_OBJECT

private slots:
    void missingImagesDrawBaseColor();
    void saturationZeroShowsImageCovered();
    void maskAlphaZeroKeepsImage();
    void baseLayerOverlay();
    void baseLayerHalfMask();
    void strongLayerHardLight();
    void glowLayerScreen();
    void barAndKnob();
    void barHidden();
    void knobAtEdgeInside();
    void voteTransition();
    void transitionFrames();
    void sharedRegler();
    void autoStepsCached();
    void autoWrapsAtEdge();
    void frameTimerOnlyWhileRunning();
    void paintUsesCachedImage();
    void paintScaledLayers();
    void setFilesLoadsOnlyValid();
    void renderTimeFullHd();

private:
    BackgroundRenderer *withImages(BackgroundRenderer *renderer)
    {
        renderer->setImages(testImage(), testWaves(), testGlow());
        return renderer;
    }
};

void TestBackgroundRenderer::missingImagesDrawBaseColor()
{
    BackgroundRenderer renderer;
    renderer.setImages(testImage(), testWaves(), QImage()); // eine Datei fehlt
    QVERIFY(!renderer.hasImages());
    const QImage image = renderer.render(backgroundSource(100, 100), 195);
    QCOMPARE(image.size(), QSize(kBoxW, kBoxH));
    for (const QPoint p : {QPoint(0, 0), QPoint(20, 60), QPoint(90, 30), QPoint(127, 71)})
        comparePixel(pixel(image, p.x(), p.y()), kBase, 0, "Grundfarbe");
}

void TestBackgroundRenderer::saturationZeroShowsImageCovered()
{
    BackgroundRenderer renderer;
    withImages(&renderer);
    const QImage image = renderer.render(backgroundSource(0, 100), 195);
    comparePixel(pixel(image, 16, 36), kRed, 0, "rotes Band");
    comparePixel(pixel(image, 48, 36), {0, 1, 0}, 0, "grünes Band");
    comparePixel(pixel(image, 80, 36), kGray, 0, "graues Band");
    comparePixel(pixel(image, 112, 36), kWhite, 0, "weisses Band");

    // Kasten 128 x 128: Massstab 128/36, Bild 227,6 breit, mittig, links 49,8 abgeschnitten;
    // die Grenze rot/grün liegt bei x = 7,1, grün/grau bei 64 (Mitte).
    dss::Source square = backgroundSource(0, 0);
    square.height = 128;
    const QImage covered = renderer.render(square, 195);
    QCOMPARE(covered.size(), QSize(128, 128));
    comparePixel(pixel(covered, 2, 64), kRed, 0, "cover links");
    comparePixel(pixel(covered, 40, 64), {0, 1, 0}, 0, "cover Mitte links");
    comparePixel(pixel(covered, 90, 64), kGray, 0, "cover Mitte rechts");
}

void TestBackgroundRenderer::maskAlphaZeroKeepsImage()
{
    BackgroundRenderer renderer;
    withImages(&renderer);
    // oben Wellen-Alpha 0, links Glow-Alpha 0: kein Farbschicht wirkt
    const QImage image = renderer.render(backgroundSource(200, 100), 195);
    comparePixel(pixel(image, 16, 10), kRed, 0, "rot ohne Maske");
    comparePixel(pixel(image, 50, 10), {0, 1, 0}, 0, "grün ohne Maske");
}

void TestBackgroundRenderer::baseLayerOverlay()
{
    BackgroundRenderer renderer;
    withImages(&renderer);
    const QImage image = renderer.render(backgroundSource(100, 0), 195);
    for (const QPoint p : {QPoint(70, 52), QPoint(80, 60), QPoint(94, 70)}) {
        const Rgb cs = layerColor(dss::BackgroundLayer::Base, 100, p.x(), p.y());
        comparePixel(pixel(image, p.x(), p.y()), composite(kGray, cs, 1.0, overlay), 3,
                     "Grund overlay auf grau");
    }
    // Weiss und Rot sind Fixpunkte von overlay
    comparePixel(pixel(image, 112, 60), kWhite, 0, "weiss bleibt");
    comparePixel(pixel(image, 16, 60), kRed, 0, "rot bleibt");

    // Sättigung 50: Deckkraft 0,5
    const QImage half = renderer.render(backgroundSource(50, 0), 195);
    const Rgb cs = layerColor(dss::BackgroundLayer::Base, 50, 80, 60);
    comparePixel(pixel(half, 80, 60), composite(kGray, cs, 0.5, overlay), 3, "Grund Deckkraft 0,5");
}

void TestBackgroundRenderer::baseLayerHalfMask()
{
    BackgroundRenderer renderer;
    withImages(&renderer);
    const QImage image = renderer.render(backgroundSource(100, 0), 195);
    const Rgb cs = layerColor(dss::BackgroundLayer::Base, 100, 80, 36);
    comparePixel(pixel(image, 80, 36), composite(kGray, cs, 128 / 255.0, overlay), 3,
                 "Maske Alpha 128");
}

void TestBackgroundRenderer::strongLayerHardLight()
{
    BackgroundRenderer renderer;
    withImages(&renderer);
    // Sättigung 200: Grund mit Chroma × 2 deckend, darüber Kräftig mit 0,35 × 1
    const QImage image = renderer.render(backgroundSource(200, 0), 195);
    const Rgb base = layerColor(dss::BackgroundLayer::Base, 200, 80, 60);
    const Rgb strong = layerColor(dss::BackgroundLayer::Strong, 200, 80, 60);
    const Rgb afterBase = composite(kGray, base, 1.0, overlay);
    comparePixel(pixel(image, 80, 60), composite(afterBase, strong, 0.35, hardLight), 4,
                 "Kräftig hard-light");
    QCOMPARE(dss::layerOpacity(dss::BackgroundLayer::Strong, 150, 0), 0.35 * 0.5);
}

void TestBackgroundRenderer::glowLayerScreen()
{
    BackgroundRenderer renderer;
    withImages(&renderer);
    // oben rechts: Wellen-Alpha 0, Glow-Alpha 255; Deckkraft 0,36 × g × min(s, 1)
    const QImage image = renderer.render(backgroundSource(100, 100), 195);
    const Rgb glow = layerColor(dss::BackgroundLayer::Glow, 100, 80, 10);
    comparePixel(pixel(image, 80, 10), composite(kGray, glow, 0.36, screen), 3, "Glow screen");
    const QImage low = renderer.render(backgroundSource(100, 20), 195);
    comparePixel(pixel(low, 80, 10), composite(kGray, glow, 0.36 * 0.2, screen), 3, "Glow 20 %");
}

void TestBackgroundRenderer::barAndKnob()
{
    BackgroundRenderer renderer; // ohne Bilder: Grundfarbe und Leiste
    dss::Source source = backgroundSource(100, 20, 195, true);
    source.background.barHeight = 12;
    const QImage image = renderer.render(source, 195);

    // Leiste: unterste 12 Zeilen über die ganze Breite; Farbkreis 0 → 360 auf der Bahn des Reglers
    // (Radius 15: x 15 bis 113), davor und danach die Farbe des Endes (P16 N1)
    const QList<dss::ColorStop> bar = dss::barStops();
    const dss::KnobTrack track = dss::knobTrack(kBoxW, 12);
    QCOMPARE(track.start, 15.0);
    QCOMPARE(track.end, 113.0);
    for (const int x : {2, 30, 110, 125})
        comparePixel(pixel(image, x, 68), stopsAt(bar, (x + 0.5 - 15) / 98), 3, "Leiste");
    comparePixel(pixel(image, 0, 71), stopsAt(bar, 0), 3, "Leiste links aussen");
    comparePixel(pixel(image, 127, 71), stopsAt(bar, 1), 3, "Leiste rechts aussen");
    comparePixel(pixel(image, 30, 40), kBase, 0, "über der Leiste");

    // Regler bei 15 + 195/360 × 98 = 68,1, 1 px über dem Rand: Mitte y = 72 − 15 − 1 = 56; Radius
    // 15, Ring 3
    comparePixel(pixel(image, 68, 56), fromSrgb(dss::barColor(195)), 2, "Füllung des Reglers");
    comparePixel(pixel(image, 68, 42), kWhite, 2, "Ring oben");  // Abstand 13,5
    comparePixel(pixel(image, 68, 69), kWhite, 2, "Ring unten"); // Abstand 13,5: ganz im Bild
    comparePixel(pixel(image, 68, 45), fromSrgb(dss::barColor(195)), 2, "innerhalb des Rings");
    // Schatten: knapp ausserhalb des Kreises dunkler als die Grundfarbe, weit weg nicht
    const Rgb shadow = pixel(image, 68, 39); // Abstand 16,5
    QVERIFY2(shadow.r < kBase.r, "Schatten über dem Regler");
    comparePixel(pixel(image, 68, 29), kBase, 0, "kein Schatten in 26 px Abstand");
}

void TestBackgroundRenderer::barHidden()
{
    BackgroundRenderer renderer;
    const QImage image = renderer.render(backgroundSource(100, 20, 195, false), 195);
    comparePixel(pixel(image, 69, 66), kBase, 0, "ohne Leiste");
    comparePixel(pixel(image, 2, 71), kBase, 0, "ohne Leiste unten");
}

void TestBackgroundRenderer::knobAtEdgeInside()
{
    // P16 N1: Der Kreis liegt an beiden Enden ganz im Bild, nur einmal
    BackgroundRenderer renderer;
    const dss::Source source = backgroundSource(100, 20, 0, true);
    const Rgb red = fromSrgb(dss::barColor(0));
    const QImage atZero = renderer.render(source, 0);
    comparePixel(pixel(atZero, 15, 56), red, 3, "Regler bei 0: Mitte 15");
    comparePixel(pixel(atZero, 1, 56), kWhite, 3, "Ring am linken Rand"); // Abstand 13,5
    comparePixel(pixel(atZero, 15, 69), kWhite, 3, "Ring unten");
    comparePixel(pixel(atZero, 126, 68), stopsAt(dss::barStops(), 1), 3, "rechts kein zweiter Regler");

    // Farbton 359: Mitte bei 15 + 359/360 × 98 = 112,7, links nichts
    const QImage near = renderer.render(source, 359);
    comparePixel(pixel(near, 112, 56), fromSrgb(dss::barColor(359)), 3, "Regler bei 359");
    comparePixel(pixel(near, 126, 56), kWhite, 3, "Ring am rechten Rand"); // Abstand 13,8
    comparePixel(pixel(near, 1, 68), stopsAt(dss::barStops(), 0), 3, "links kein zweiter Regler");

    // Schmaler als der Kreis: Mitte des Kastens
    const dss::KnobTrack narrow = dss::knobTrack(20, 12);
    QCOMPARE(narrow.x(0), 10.0);
    QCOMPARE(narrow.x(270), 10.0);
}

void TestBackgroundRenderer::voteTransition()
{
    BackgroundRenderer renderer;
    qint64 now = 1000;
    renderer.setClock([&now] { return now; });
    dss::BackgroundProperties vote;
    vote.hueMode = dss::HueMode::Vote;
    vote.hue = 195;
    dss::BackgroundProperties fixed = vote;
    fixed.hueMode = dss::HueMode::Fixed;
    fixed.hue = 40;

    QCOMPARE(renderer.currentHue(vote), 195.0); // keine Stimme: Farbton der Quelle
    QVERIFY(!renderer.transitionRunning());

    // Übergang 350 → 10 über 0/360, beim Empfang schon 1 s alt
    renderer.setVote(10.0, 350, 1000);
    QVERIFY(renderer.transitionRunning());
    QCOMPARE(renderer.currentHue(vote), dss::transitionHue(350, 10, 1000));
    QCOMPARE(renderer.currentHue(fixed), 40.0); // fest: Abstimmung zählt nicht
    now += 1000; // Mitte
    QVERIFY(std::abs(renderer.currentHue(vote)) < 1e-9 || std::abs(renderer.currentHue(vote) - 360) < 1e-9);
    now += 2000; // Ende
    QVERIFY(!renderer.transitionRunning());
    QCOMPARE(renderer.currentHue(vote), 10.0);

    // Stand zurückgesetzt: wieder der Farbton der Quelle
    renderer.setVote(std::nullopt, 10, 0);
    QCOMPARE(renderer.currentHue(vote), 195.0);
    QVERIFY(!renderer.transitionRunning());
}

void TestBackgroundRenderer::transitionFrames()
{
    BackgroundRenderer renderer;
    qint64 now = 0;
    renderer.setClock([&now] { return now; });
    QSignalSpy spy(&renderer, &BackgroundRenderer::changed);
    renderer.setVote(100.0, 0, 0);
    QCOMPARE(spy.count(), 1);
    // während des Übergangs ein Bild je 33 ms
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 4, 1000);
    now = dss::kHueTransitionMs; // Ende: noch ein Bild, dann Ruhe
    QTest::qWait(100);
    const qsizetype stopped = spy.count();
    QTest::qWait(150);
    QCOMPARE(spy.count(), stopped);

    // Stimme, deren Übergang schon vorbei ist: ein Bild, kein Takt
    spy.clear();
    renderer.setVote(200.0, 100, dss::kHueTransitionMs + 10);
    QTest::qWait(150);
    QCOMPARE(spy.count(), 1);
}

// P17 G3: Der Zeichner liest den Farbton nur aus dem ReglerState; setVote schreibt in den
// gemeinsamen Stand, den auch andere Leser sehen. Im Modus «Automatisch» folgt er dem Durchlauf.
void TestBackgroundRenderer::sharedRegler()
{
    dss::ReglerState regler;
    qint64 now = 500;
    regler.setClock([&now] { return now; });
    BackgroundRenderer renderer;
    renderer.setRegler(&regler);
    QCOMPARE(&renderer.regler(), &regler);
    dss::BackgroundProperties vote;
    vote.hueMode = dss::HueMode::Vote;
    vote.hue = 195;

    renderer.setVote(10.0, 350, 1000);
    QCOMPARE(regler.hue(now), std::optional<double>(dss::transitionHue(350, 10, 1000)));
    QCOMPARE(renderer.currentHue(vote), *regler.hue(now));

    // Stand direkt im ReglerState gesetzt (wie später aus color_vote): der Zeichner folgt
    regler.setVote(120.0, 120, 0);
    QCOMPARE(renderer.currentHue(vote), 120.0);
    QVERIFY(!renderer.transitionRunning());

    // Durchlauf: eine Runde in 60 s, Anker 30°; nach 15 s 120° weiter
    regler.setMode(dss::ReglerMode::Auto, 30, 0, 60000);
    QVERIFY(renderer.transitionRunning());
    now += 15000;
    QCOMPARE(renderer.currentHue(vote), 120.0);
    now += 1000; // 6° weiter
    QVERIFY(std::abs(renderer.currentHue(vote) - 126.0) < 1e-9);

    // Ohne gemeinsamen Stand nutzt der Zeichner wieder seinen eigenen (keine Stimme)
    renderer.setRegler(nullptr);
    QCOMPARE(renderer.currentHue(vote), 195.0);
}

namespace {

QImage paintToCanvas(const BackgroundRenderer &renderer, const dss::Source &source)
{
    QImage canvas(source.width, source.height, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);
    QPainter p(&canvas);
    renderer.paint(&p, source);
    p.end();
    return canvas;
}

} // namespace

// P17 B3 (Plan 6): Im Durchlauf zeichnet paint die Schichten nur bei neuer Farbstufe (0,5°) neu, den
// Regler stufenlos in jedem Bild. Eine Runde in 72 s: 5° je Sekunde, eine Stufe je 100 ms.
void TestBackgroundRenderer::autoStepsCached()
{
    dss::ReglerState regler;
    qint64 now = 0;
    regler.setClock([&now] { return now; });
    regler.setMode(dss::ReglerMode::Auto, 100, 0, 72000);
    BackgroundRenderer renderer;
    withImages(&renderer);
    renderer.setRegler(&regler);
    dss::Source source = backgroundSource(150, 40, 195, true);
    source.background.hueMode = dss::HueMode::Vote;

    now = 10; // 100,05°: Stufe 100
    QCOMPARE(renderer.layerHue(source.background), 100.0);
    QVERIFY(std::abs(renderer.currentHue(source.background) - 100.05) < 1e-9);
    quint64 layers = renderer.layerRenders();
    const QImage first = paintToCanvas(renderer, source);
    QCOMPARE(renderer.layerRenders(), layers + 1);
    QCOMPARE(first, renderer.render(source, 100, renderer.currentHue(source.background)));

    now = 90; // 100,45°: gleiche Stufe, die Schichten kommen aus dem Zwischenspeicher
    QCOMPARE(renderer.layerHue(source.background), 100.0);
    layers = renderer.layerRenders();
    const QImage second = paintToCanvas(renderer, source);
    QCOMPARE(renderer.layerRenders(), layers);
    QVERIFY2(second != first, "Regler stufenlos weiter");
    QCOMPARE(second, renderer.render(source, 100, renderer.currentHue(source.background)));
    // Nur Leiste und Regler unterscheiden sich: über der Leiste gleiche Pixel
    QCOMPARE(second.copy(0, 0, kBoxW, 20), first.copy(0, 0, kBoxW, 20));

    now = 100; // 100,5°: neue Stufe
    QCOMPARE(renderer.layerHue(source.background), 100.5);
    layers = renderer.layerRenders();
    paintToCanvas(renderer, source);
    QCOMPARE(renderer.layerRenders(), layers + 1);

    // Fest bleibt fest, auch im Durchlauf (Plan 6)
    dss::Source fixed = source;
    fixed.background.hueMode = dss::HueMode::Fixed;
    QCOMPARE(renderer.layerHue(fixed.background), 195.0);
    QCOMPARE(renderer.currentHue(fixed.background), 195.0);
}

// P17 B3: Über 0/360 springt der Regler vom rechten Ende der Bahn zum linken (gleiche Farbe), die
// Schichten gehen von der Stufe 359,5 auf 0.
void TestBackgroundRenderer::autoWrapsAtEdge()
{
    dss::ReglerState regler;
    qint64 now = 0;
    regler.setClock([&now] { return now; });
    regler.setMode(dss::ReglerMode::Auto, 359.5, 0, 72000); // 5° je Sekunde
    BackgroundRenderer renderer; // ohne Bilder: Grundfarbe und Leiste
    renderer.setRegler(&regler);
    dss::Source source = backgroundSource(100, 20, 195, true);
    source.background.hueMode = dss::HueMode::Vote;

    now = 80; // 359,9°: Mitte bei 15 + 359,9/360 × 98 = 113,0
    QCOMPARE(renderer.layerHue(source.background), 359.5);
    const QImage before = paintToCanvas(renderer, source);
    comparePixel(pixel(before, 113, 56), fromSrgb(dss::barColor(359.9)), 3, "Regler am rechten Ende");
    comparePixel(pixel(before, 126, 56), kWhite, 3, "Ring am rechten Rand");
    comparePixel(pixel(before, 1, 68), stopsAt(dss::barStops(), 0), 3, "links kein Regler");

    now = 140; // 360,2° = 0,2°: Mitte bei 15,05
    QVERIFY(std::abs(renderer.currentHue(source.background) - 0.2) < 1e-9);
    QCOMPARE(renderer.layerHue(source.background), 0.0);
    const QImage after = paintToCanvas(renderer, source);
    comparePixel(pixel(after, 15, 56), fromSrgb(dss::barColor(0.2)), 3, "Regler am linken Ende");
    comparePixel(pixel(after, 1, 56), kWhite, 3, "Ring am linken Rand");
    comparePixel(pixel(after, 126, 68), stopsAt(dss::barStops(), 1), 3, "rechts kein Regler");
}

// P17 B3: Takt nur, solange ein Übergang oder der Durchlauf läuft; «Kanalpunkte» in Ruhe ohne Takt
void TestBackgroundRenderer::frameTimerOnlyWhileRunning()
{
    dss::ReglerState regler;
    regler.setVote(120.0, 120, 0); // Stimme ohne Übergang (gleicher Start und Ziel)
    BackgroundRenderer renderer;
    QSignalSpy spy(&renderer, &BackgroundRenderer::changed);
    renderer.setRegler(&regler);
    QCOMPARE(spy.count(), 1);
    QTest::qWait(150);
    QCOMPARE(spy.count(), 1);

    // Durchlauf: ein Bild je 33 ms, solange er läuft
    regler.setMode(dss::ReglerMode::Auto, 120, 0, 5 * 60000);
    renderer.setRegler(&regler);
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 5, 1000);

    // zurück auf «Kanalpunkte» ohne Übergang: noch ein Bild, dann Ruhe
    regler.setMode(dss::ReglerMode::Points);
    QTest::qWait(100);
    const qsizetype stopped = spy.count();
    QTest::qWait(150);
    QCOMPARE(spy.count(), stopped);
}

void TestBackgroundRenderer::paintUsesCachedImage()
{
    BackgroundRenderer renderer;
    withImages(&renderer);
    const dss::Source source = backgroundSource(150, 40, 300, true);
    const QImage expected = renderer.render(source, 300);

    QImage canvas(kBoxW, kBoxH, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);
    {
        QPainter p(&canvas);
        renderer.paint(&p, source);
    }
    QCOMPARE(canvas, expected);
    {
        QPainter p(&canvas);
        renderer.paint(&p, source); // aus dem Zwischenspeicher, gleiches Bild
    }
    QCOMPARE(canvas, expected);

    // Änderung des Farbtons zeichnet neu
    dss::Source other = source;
    other.background.hue = 120;
    {
        QPainter p(&canvas);
        renderer.paint(&p, other);
    }
    QCOMPARE(canvas, renderer.render(other, 120));
}

// P17 N2: Verkleinert (Leinwand des Editors) zeichnet paint die Schichten nur in Gerätepixeln. Das
// Bild gleicht dem ganzen Bild verkleinert; Abweichungen nur an den harten Kanten der Testbilder
// (Mischmodi auf verkleinerten Masken). Bei Massstab 1 bleibt es bitgleich (paintUsesCachedImage).
void TestBackgroundRenderer::paintScaledLayers()
{
    BackgroundRenderer renderer;
    withImages(&renderer);
    dss::Source source = backgroundSource(150, 40, 300, false);
    source.width = 1024;
    source.height = 576;
    const QImage full = renderer.render(source, 300);
    QImage expected(256, 144, QImage::Format_ARGB32_Premultiplied);
    expected.fill(Qt::transparent);
    {
        QPainter p(&expected);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(QRectF(0, 0, 256, 144), full);
    }
    QImage canvas(256, 144, QImage::Format_ARGB32_Premultiplied);
    const auto paintScaled = [&] {
        canvas.fill(Qt::transparent);
        QPainter p(&canvas);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.scale(0.25, 0.25);
        renderer.paint(&p, source);
    };
    const quint64 layers = renderer.layerRenders();
    paintScaled();
    QCOMPARE(renderer.layerRenders(), layers + 1);
    paintScaled(); // aus dem Zwischenspeicher
    QCOMPARE(renderer.layerRenders(), layers + 1);

    double sum = 0;
    int largest = 0;
    int over16 = 0;
    for (int y = 0; y < canvas.height(); ++y) {
        for (int x = 0; x < canvas.width(); ++x) {
            const QRgb a = canvas.pixel(x, y);
            const QRgb b = expected.pixel(x, y);
            const int d = std::max({std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)),
                                    std::abs(qBlue(a) - qBlue(b)), std::abs(qAlpha(a) - qAlpha(b))});
            sum += d;
            largest = std::max(largest, d);
            over16 += d > 16 ? 1 : 0;
        }
    }
    const double mean = sum / (canvas.width() * canvas.height());
    qInfo("verkleinert gegen ganzes Bild verkleinert: mittel %.3f, grösste %d, über 16: %d von %d Pixeln",
          mean, largest, over16, canvas.width() * canvas.height());
    // Gemessen 2026-12-03: mittel 0,082, grösste 2
    QVERIFY(mean < 0.5);
    QVERIFY(largest <= 8);
}

void TestBackgroundRenderer::setFilesLoadsOnlyValid()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(testImage().save(dir.filePath(QStringLiteral("bild.jpg")), "JPG", 95));
    QVERIFY(testWaves().save(dir.filePath(QStringLiteral("maske-wellen.png")), "PNG"));
    QVERIFY(testGlow().save(dir.filePath(QStringLiteral("maske-glow.png")), "PNG"));

    dss::BackgroundFilesInfo info;
    for (const dss::BackgroundFileKind kind : dss::kBackgroundFileKinds) {
        info.at(kind).present = true;
        info.at(kind).sha256 = QStringLiteral("%1").arg(int(kind)).repeated(64).left(64);
    }
    info.at(dss::BackgroundFileKind::Glow).error = QStringLiteral("Maske ohne Alpha");

    BackgroundRenderer renderer;
    QSignalSpy spy(&renderer, &BackgroundRenderer::changed);
    renderer.setFiles(dir.path(), info);
    QVERIFY(!renderer.hasImages()); // ungültige Datei zählt als fehlend
    QCOMPARE(spy.count(), 1);

    info.at(dss::BackgroundFileKind::Glow).error.clear();
    renderer.setFiles(dir.path(), info);
    QVERIFY(renderer.hasImages());
    QCOMPARE(spy.count(), 2);
    renderer.setFiles(dir.path(), info); // gleicher Stand: nichts neu
    QCOMPARE(spy.count(), 2);

    // geladenes JPEG im Kasten: rotes Band bleibt (fast) rot bei Sättigung 0
    const QImage image = renderer.render(backgroundSource(0, 0), 195);
    comparePixel(pixel(image, 8, 36), kRed, 12, "JPEG rot");
}

// Zeit für ein Bild 1920 x 1080 mit allen Schichten und Leiste (ein Bild je Takt im Übergang).
// Nur Ausgabe, keine Grenze: die Zeit hängt von der Last auf dem Rechner ab.
void TestBackgroundRenderer::renderTimeFullHd()
{
    BackgroundRenderer renderer;
    withImages(&renderer);
    // Standard (50/20, Grund und Glow) und alle drei Schichten (150/40)
    for (const auto &[saturation, glow] : {std::pair(50, 20), std::pair(150, 40)}) {
        dss::Source source = backgroundSource(saturation, glow, 195, true);
        source.width = 1920;
        source.height = 1080;
        renderer.render(source, 0); // Bilder einmal auf die Grösse bringen
        QElapsedTimer timer;
        timer.start();
        constexpr int kFrames = 10;
        for (int i = 0; i < kFrames; ++i)
            renderer.render(source, i * 30);
        qInfo("Bild 1920 x 1080, Sättigung %d, Glow %d: %.1f ms je Bild", saturation, glow,
              double(timer.nsecsElapsed()) / kFrames / 1e6);
    }

    // P17 B3: Durchlauf mit 5 min je Runde, 3 s lang je 33 ms ein Bild mit paint wie im Editor.
    // Schichten nur je Stufe (alle 417 ms), Leiste und Regler je Bild. Der zweite Lauf mit 60 px
    // zeigt den Dauerbetrieb: die Schatten der 16 Lagen des Reglers sind dann schon gerechnet.
    dss::ReglerState regler;
    qint64 now = 0;
    regler.setClock([&now] { return now; });
    regler.setMode(dss::ReglerMode::Auto, 195, 0, 5 * 60000);
    renderer.setRegler(&regler);
    for (const int barHeight : {12, 60, 60}) {
        dss::Source source = backgroundSource(150, 40, 195, true);
        source.background.hueMode = dss::HueMode::Vote;
        source.background.barHeight = barHeight;
        source.width = 1920;
        source.height = 1080;
        QImage canvas(1920, 1080, QImage::Format_ARGB32_Premultiplied);
        now = 0;
        const quint64 layersBefore = renderer.layerRenders();
        QElapsedTimer timer;
        timer.start();
        constexpr int kFrames = 3000 / BackgroundRenderer::kTransitionFrameMs;
        for (int i = 0; i < kFrames; ++i) {
            now = qint64(i) * BackgroundRenderer::kTransitionFrameMs;
            QPainter p(&canvas);
            renderer.paint(&p, source);
        }
        qInfo("Durchlauf 1920 x 1080, Leiste %d px: %.1f ms je Bild, %llu Schichtbilder in %d Bildern",
              barHeight, double(timer.nsecsElapsed()) / kFrames / 1e6,
              static_cast<unsigned long long>(renderer.layerRenders() - layersBefore), kFrames);
    }

    // P17 N2: wie in der Leinwand der Lastprobe (Runde 1 min, eine Stufe je 83 ms, Overlay
    // 1920 x 1080 in 475 x 267, Leiste 12 px)
    regler.setMode(dss::ReglerMode::Auto, 195, 0, 60000);
    {
        dss::Source source = backgroundSource(150, 40, 195, true);
        source.background.hueMode = dss::HueMode::Vote;
        source.width = 1920;
        source.height = 1080;
        QImage canvas(475, 267, QImage::Format_ARGB32_Premultiplied);
        now = 0;
        const quint64 layersBefore = renderer.layerRenders();
        QElapsedTimer timer;
        timer.start();
        constexpr int kFrames = 3000 / BackgroundRenderer::kTransitionFrameMs;
        for (int i = 0; i < kFrames; ++i) {
            now = qint64(i) * BackgroundRenderer::kTransitionFrameMs;
            QPainter p(&canvas);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.scale(267.0 / 1080, 267.0 / 1080);
            renderer.paint(&p, source);
        }
        qInfo("Durchlauf Runde 1 min, Leinwand 475 x 267: %.2f ms je Bild, %llu Schichtbilder in %d Bildern",
              double(timer.nsecsElapsed()) / kFrames / 1e6,
              static_cast<unsigned long long>(renderer.layerRenders() - layersBefore), kFrames);
    }
}

QTEST_GUILESS_MAIN(TestBackgroundRenderer)
#include "tst_hintergrundzeichner.moc"
