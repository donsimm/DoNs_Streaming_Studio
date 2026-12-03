// P16 A6: Zeichner der Quelle «Chat» im Editor (ChatRenderer, dss_render) ohne Fenster: Kopf mit
// Symbol und Name, Text, Emotes (animiert), fehlende Bilder, GIF, Schatten, Einblenden, Nachrücken,
// Ausblenden, Takt; dazu die gemeinsamen Formeln (chatlayout.h) und die Bilder des Fensters
// (OverlayChatImages). Testsymbole sind eigene Formen (tests/daten/chat/), keine Markenlogos.

#include "chatlayout.h"
#include "chatrenderer.h"
#include "overlayimage.h"
#include "overlaychatimages.h"
#include "sourcerenderer.h"

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QPainter>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

constexpr int kFontSize = 26;
constexpr double kLineHeight = kFontSize * dss::chatlayout::kLineHeightFactor; // 37,7
constexpr double kGap = kFontSize * dss::chatlayout::kMessageGapFactor;        // 19,5
constexpr double kMessageHeight = 115.4; // Kopfzeile, eine Textzeile, GIF 40 px
constexpr int kBoxWidth = 400;
constexpr int kBoxHeight = 200;
constexpr double kTop = kBoxHeight - kMessageHeight; // neueste unten bündig
const QString kEmoteUrl = QStringLiteral("https://emote.test/1");
const QString kMissingUrl = QStringLiteral("https://emote.test/fehlt");
const QString kGifUrl = QStringLiteral("https://gif.test/1");

// Bilder ohne Dekodieren: Emote grün, ab 100 ms jeder Runde von 200 ms blau; GIF gelb
class FakeImages final : public ChatImageSource
{
public:
    FakeImages()
    {
        green = QImage(30, 30, QImage::Format_ARGB32_Premultiplied);
        green.fill(Qt::green);
        blue = QImage(30, 30, QImage::Format_ARGB32_Premultiplied);
        blue.fill(Qt::blue);
        yellow = QImage(60, 40, QImage::Format_ARGB32_Premultiplied);
        yellow.fill(Qt::yellow);
    }
    const QImage *chatFrame(const QString &url, qint64 clockMs) const override
    {
        if (url == kEmoteUrl)
            return clockMs % 200 < 100 ? &green : &blue;
        if (url == kGifUrl)
            return &yellow;
        return nullptr;
    }
    bool chatAnimated(const QString &url) const override { return url == kEmoteUrl && animated; }

    QImage green, blue, yellow;
    bool animated = true;
};

dss::ChatSourceInfo sourceInfo(const QUuid &id, qint64 ageMs, std::optional<qint64> fadeAtMs = std::nullopt)
{
    dss::ChatSourceInfo info;
    info.source = id;
    dss::ChatMessageInfo m;
    m.id = QStringLiteral("twitch:1");
    m.platform = QStringLiteral("twitch");
    m.name = QStringLiteral("Zuschauer42");
    m.nameColor = QStringLiteral("#FF0000");
    m.icon = true;
    m.iconSize = kLineHeight;
    m.nameX = kLineHeight + kFontSize * dss::chatlayout::kIconGapFactor;
    m.lineHeight = kLineHeight;
    m.nameBaseline = 26;
    m.textBaseline = 26;
    dss::ChatLineInfo line;
    line.y = kLineHeight;
    line.runs.append({QStringLiteral("Hallo "), {}, m.nameX, 60, 0, false, false});
    line.runs.append({QStringLiteral("Kappa"), QStringLiteral("k1"), 110, 30, 30, true, false});
    line.runs.append({QStringLiteral("Fehlt"), QStringLiteral("k2"), 150, 30, 30, false, false});
    m.lines.append(line);
    m.gifs.append({QStringLiteral("g1"), m.nameX, 2 * kLineHeight, 60, 40});
    m.height = kMessageHeight;
    m.top = kTop;
    m.ageMs = ageMs;
    m.fadeAtMs = fadeAtMs;
    info.messages.append(m);
    info.images.insert(QStringLiteral("k1"), kEmoteUrl);
    info.images.insert(QStringLiteral("k2"), kMissingUrl);
    info.images.insert(QStringLiteral("g1"), kGifUrl);
    return info;
}

// P16 N2 (M1): volle Quelle wie in der Lastprobe (520 × 1000), count Nachrichten untereinander,
// die neueste mit Alter newestAgeMs (rückt nach), die anderen stehen
constexpr int kFullWidth = 520;
constexpr int kFullHeight = 1000;
dss::ChatSourceInfo fullSourceInfo(const QUuid &id, int count, qint64 newestAgeMs)
{
    dss::ChatSourceInfo info = sourceInfo(id, 10'000);
    const dss::ChatMessageInfo first = info.messages.takeFirst();
    for (int i = 0; i < count; ++i) {
        dss::ChatMessageInfo m = first;
        m.id = QStringLiteral("twitch:%1").arg(i);
        m.name = QStringLiteral("Zuschauer%1").arg(i);
        m.top = kFullHeight - (count - i) * (kMessageHeight + kGap) + kGap;
        m.ageMs = i == count - 1 ? newestAgeMs : 10'000 + 1000 * (count - i);
        info.messages.append(m);
    }
    return info;
}

// Schatten wie dss::chatShadow vor P16 N2: über alle Pixel, gleiche Reihenfolge der Summen
// (Vergleich für die Beschränkung auf den Bereich mit Inhalt)
QImage denseShadow(const QImage &content, double sigma, double alpha)
{
    const QImage src = content.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int w = src.width();
    const int h = src.height();
    std::vector<float> mask(size_t(w) * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            mask[size_t(y) * w + x] = float(qAlpha(src.pixel(x, y)));
    const int radius = std::max(1, int(std::ceil(3 * sigma)));
    std::vector<float> kernel(size_t(2 * radius + 1));
    float sum = 0;
    for (int i = -radius; i <= radius; ++i) {
        kernel[size_t(i + radius)] = float(std::exp(-(i * i) / (2 * sigma * sigma)));
        sum += kernel[size_t(i + radius)];
    }
    for (float &k : kernel)
        k /= sum;
    std::vector<float> tmp(mask.size());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float v = 0;
            for (int i = std::max(-radius, -x); i <= std::min(radius, w - 1 - x); ++i)
                v += kernel[size_t(i + radius)] * mask[size_t(y) * w + x + i];
            tmp[size_t(y) * w + x] = v;
        }
    QImage out(w, h, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float v = 0;
            for (int i = std::max(-radius, -y); i <= std::min(radius, h - 1 - y); ++i)
                v += kernel[size_t(i + radius)] * tmp[size_t(y + i) * w + x];
            out.setPixel(x, y, qRgba(0, 0, 0, std::clamp(int(std::lround(v * alpha)), 0, 255)));
        }
    return out;
}

// Mitte des Emotes k1 ohne Nachrücken
const QPoint kEmoteCenter(125, int(kTop + kLineHeight + kLineHeight / 2));

int inkCount(const QImage &image, const QRect &area, const std::function<bool(QRgb)> &match)
{
    int count = 0;
    for (int y = area.top(); y <= area.bottom(); ++y) {
        for (int x = area.left(); x <= area.right(); ++x) {
            if (match(image.pixel(x, y)))
                ++count;
        }
    }
    return count;
}

} // namespace

class TestChatRenderer : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void iconRect();
    void riseOffset();
    void newestAtTop();
    void shadowBlur();
    void paintsMessage();
    void missingImageLeavesSpace();
    void animatesEmote();
    void shadowBelowContent();
    void fadeInAndRise();
    void fadeOut();
    void nameUsesItsFontFile();
    void ticksOnlyWhileMoving();
    void throughSourceRenderer();
    void overlayImages();
    void frameCost();

private:
    QImage render(qint64 ageMs, qint64 clockMs = 0, bool shadow = true, std::optional<qint64> fadeAtMs = std::nullopt,
                  const QString &nameFont = QStringLiteral("media/semibold.ttf"));
    dss::Source chatSource(bool shadow, const QString &nameFont) const;
    void setUp(ChatRenderer &renderer, qint64 clockMs) const;

    QTemporaryDir m_dir;
    QUuid m_id = QUuid::createUuid();
    FakeImages m_images;
};

void TestChatRenderer::initTestCase()
{
    QVERIFY(m_dir.isValid());
    QVERIFY(QDir(m_dir.path()).mkpath(QStringLiteral("media")));
    const QString fonts = QStringLiteral(DSS_TEST_BUILTIN_FONT_DIR);
    QVERIFY(QFile::copy(fonts + QStringLiteral("/BeVietnamPro-Regular.ttf"), m_dir.filePath(QStringLiteral("media/regular.ttf"))));
    QVERIFY(QFile::copy(fonts + QStringLiteral("/BeVietnamPro-SemiBold.ttf"), m_dir.filePath(QStringLiteral("media/semibold.ttf"))));
}

dss::Source TestChatRenderer::chatSource(bool shadow, const QString &nameFont) const
{
    dss::Source s;
    s.id = m_id;
    s.kind = dss::SourceKind::Chat;
    s.width = kBoxWidth;
    s.height = kBoxHeight;
    s.chat.fontFile = QStringLiteral("media/regular.ttf");
    s.chat.nameFontFile = nameFont;
    s.chat.fontSize = kFontSize;
    s.chat.textColor = QStringLiteral("#FFFFFFFF");
    s.chat.shadow = shadow;
    return s;
}

void TestChatRenderer::setUp(ChatRenderer &renderer, qint64 clockMs) const
{
    renderer.setDataDir(m_dir.path());
    const QString symbols = QStringLiteral(DSS_TEST_CHAT_DIR);
    renderer.setSymbolFiles(symbols + QStringLiteral("/twitch-farbig.svg"), symbols + QStringLiteral("/youtube-farbig.svg"));
    renderer.setImages(&m_images);
    renderer.setClock([clockMs] { return clockMs; });
}

QImage TestChatRenderer::render(qint64 ageMs, qint64 clockMs, bool shadow, std::optional<qint64> fadeAtMs,
                                const QString &nameFont)
{
    ChatRenderer renderer;
    setUp(renderer, clockMs);
    renderer.setSources({sourceInfo(m_id, ageMs, fadeAtMs)});
    QImage image(kBoxWidth, kBoxHeight, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    renderer.paint(&p, chatSource(shadow, nameFont));
    p.end();
    return image;
}

void TestChatRenderer::iconRect()
{
    // Twitch (Testsymbol quadratisch): füllt den Platz
    QCOMPARE(dss::chatIconRect(kLineHeight, QSizeF(100, 100), false), QRectF(0, 0, kLineHeight, kLineHeight));
    // Hochformat: so hoch wie der Platz, mittig
    const QRectF tall = dss::chatIconRect(28, QSizeF(2400, 2800), false);
    QCOMPARE(tall.height(), 28.0);
    QCOMPARE(tall.center(), QPointF(14, 14));
    // YouTube: Quadrat kYouTubeBoxFactor × Platz, Seitenverhältnis bleibt, mittig
    const QRectF yt = dss::chatIconRect(kLineHeight, QSizeF(200, 100), true);
    QVERIFY(qFuzzyCompare(yt.width(), kLineHeight * dss::chatlayout::kYouTubeBoxFactor));
    QVERIFY(qFuzzyCompare(yt.height(), yt.width() / 2));
    QVERIFY(qFuzzyCompare(yt.center().x(), kLineHeight / 2));
    QVERIFY(qFuzzyCompare(yt.center().y(), kLineHeight / 2));
    QVERIFY(dss::chatIconRect(kLineHeight, QSizeF(), false).isEmpty());
}

void TestChatRenderer::riseOffset()
{
    QCOMPARE(dss::chatRiseOffset(0, kMessageHeight, kFontSize), kMessageHeight + kGap);
    QCOMPARE(dss::chatRiseOffset(250, kMessageHeight, kFontSize), 0.0);
    QCOMPARE(dss::chatRiseOffset(5000, kMessageHeight, kFontSize), 0.0);
    // Hälfte der Zeit: ease-out kubisch, 1/8 des Weges bleibt
    QVERIFY(qFuzzyCompare(dss::chatRiseOffset(125, kMessageHeight, kFontSize), (kMessageHeight + kGap) / 8));
    // P17 C2: bei «oben» gespiegelt, die neueste kommt von oben herein
    const auto top = dss::ChatNewestAt::Top;
    QCOMPARE(dss::chatRiseOffset(0, kMessageHeight, kFontSize, top), -(kMessageHeight + kGap));
    QCOMPARE(dss::chatRiseOffset(250, kMessageHeight, kFontSize, top), 0.0);
    QVERIFY(qFuzzyCompare(dss::chatRiseOffset(125, kMessageHeight, kFontSize, top), -(kMessageHeight + kGap) / 8));
    QCOMPARE(dss::chatRiseOffset(125, kMessageHeight, kFontSize, dss::ChatNewestAt::Bottom),
             dss::chatRiseOffset(125, kMessageHeight, kFontSize));
}

void TestChatRenderer::newestAtTop()
{
    // P17 C2 (Plan 4.): Lage wie vom Kern bei «oben» (neueste bei 0, ältere darunter); mitten im
    // Nachrücken liegen alle um chatRiseOffset höher, die ältere rückt danach nach unten
    dss::ChatSourceInfo info = sourceInfo(m_id, 125);
    dss::ChatMessageInfo older = info.messages.first();
    older.id = QStringLiteral("twitch:0");
    older.top = kMessageHeight + kGap;
    older.ageMs = 10'000;
    info.messages.first().top = 0;
    info.messages.prepend(older);
    dss::Source source = chatSource(false, QStringLiteral("media/semibold.ttf"));
    source.chat.newestAt = dss::ChatNewestAt::Top;
    const auto paint = [&](qint64 newestAgeMs) {
        dss::ChatSourceInfo at = info;
        at.messages.last().ageMs = newestAgeMs;
        ChatRenderer renderer;
        setUp(renderer, 0);
        renderer.setSources({at});
        QImage image(kBoxWidth, kBoxHeight, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        renderer.paint(&p, source);
        return image;
    };
    const int emoteY = int(kLineHeight + kLineHeight / 2); // Mitte des Emotes ab Oberkante
    const double rise = dss::chatRiseOffset(125, kMessageHeight, kFontSize, dss::ChatNewestAt::Top);
    QVERIFY(rise < -16);
    const QImage moving = paint(125);
    // Neueste halb eingeblendet, um rise nach oben versetzt
    const QRgb newest = qUnpremultiply(moving.pixel(kEmoteCenter.x(), emoteY + int(std::lround(rise))));
    QVERIFY2(qAbs(qAlpha(newest) - 128) <= 3, qPrintable(QString::number(qAlpha(newest))));
    QVERIFY2(qGreen(newest) > 240 && qRed(newest) < 10, qPrintable(QString::number(newest, 16)));
    // Ältere voll sichtbar, ebenfalls um rise höher (noch nicht ganz unten)
    const int olderY = int(older.top) + emoteY;
    QCOMPARE(moving.pixel(kEmoteCenter.x(), olderY + int(std::lround(rise))), qRgba(0, 255, 0, 255));
    QVERIFY(qAlpha(moving.pixel(kEmoteCenter.x(), olderY + 2)) < 255);
    // In Ruhe: neueste oben bündig, ältere an ihrer Oberkante darunter
    const QImage rest = paint(1000);
    QCOMPARE(rest.pixel(kEmoteCenter.x(), emoteY), qRgba(0, 255, 0, 255));
    QCOMPARE(rest.pixel(kEmoteCenter.x(), olderY), qRgba(0, 255, 0, 255));
    // Ganz am Anfang: die neueste über dem Kasten, die ältere noch oben bündig (Höhe plus Abstand höher)
    const QImage start = paint(0);
    QCOMPARE(start.pixel(kEmoteCenter.x(), olderY - int(std::lround(kMessageHeight + kGap))), qRgba(0, 255, 0, 255));
}

void TestChatRenderer::shadowBlur()
{
    QImage dot(21, 21, QImage::Format_ARGB32_Premultiplied);
    dot.fill(Qt::transparent);
    dot.setPixel(10, 10, qRgba(255, 255, 255, 255));
    const QImage shadow = dss::chatShadow(dot, 1.5, 0.55);
    // Summe der Deckkraft bleibt (Kern normiert), Mitte am dunkelsten, symmetrisch, nur Schwarz
    double sum = 0;
    for (int y = 0; y < 21; ++y) {
        for (int x = 0; x < 21; ++x) {
            const QRgb px = shadow.pixel(x, y);
            QCOMPARE(qRed(px) + qGreen(px) + qBlue(px), 0);
            sum += qAlpha(px);
        }
    }
    // Toleranz: jedes Pixel wird auf ganze Werte gerundet (gemessen 134 statt 140,25)
    QVERIFY2(qAbs(sum - 255 * 0.55) < 10, qPrintable(QString::number(sum)));
    QCOMPARE(qAlpha(shadow.pixel(9, 10)), qAlpha(shadow.pixel(11, 10)));
    QCOMPARE(qAlpha(shadow.pixel(10, 9)), qAlpha(shadow.pixel(10, 11)));
    QVERIFY(qAlpha(shadow.pixel(10, 10)) > qAlpha(shadow.pixel(11, 10)));
    QCOMPARE(qAlpha(shadow.pixel(0, 0)), 0);
    // Ohne Unschärfe: nur die Deckkraft
    QCOMPARE(qAlpha(dss::chatShadow(dot, 0, 0.55).pixel(10, 10)), 140);
    // P16 N2: nur im Bereich mit Inhalt gerechnet, gleich wie über alle Pixel (auch Inhalt am Rand)
    QCOMPARE(shadow, denseShadow(dot, 1.5, 0.55));
    QImage edges(40, 30, QImage::Format_ARGB32_Premultiplied);
    edges.fill(Qt::transparent);
    edges.setPixel(0, 0, qRgba(200, 200, 200, 200));
    edges.setPixel(39, 12, qRgba(255, 255, 255, 255));
    edges.setPixel(17, 29, qRgba(30, 30, 30, 30));
    QCOMPARE(dss::chatShadow(edges, 1.5, 0.55), denseShadow(edges, 1.5, 0.55));
    // P17 N2: mehrere Abschnitte je Zeile (Rahmen wie der Grundschein der Farbfläche, Lücken knapp
    // über und unter 2 · Radius + 1)
    QImage frame(120, 80, QImage::Format_ARGB32_Premultiplied);
    frame.fill(Qt::transparent);
    {
        QPainter p(&frame);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(Qt::white, 5));
        p.drawRoundedRect(QRectF(10.5, 8.5, 95, 60), 9, 9);
    }
    frame.setPixel(30, 40, qRgba(255, 255, 255, 255)); // Lücke zum linken Rand des Rahmens
    frame.setPixel(50, 40, qRgba(90, 90, 90, 90));
    frame.setPixel(60, 40, qRgba(255, 255, 255, 255)); // Lücke 9 = 2 · 4 + 1 bei σ 1,2
    QCOMPARE(dss::chatShadow(frame, 2.5, 0.6), denseShadow(frame, 2.5, 0.6));
    QCOMPARE(dss::chatShadow(frame, 1.2, 0.6), denseShadow(frame, 1.2, 0.6));
    QImage empty(10, 10, QImage::Format_ARGB32_Premultiplied);
    empty.fill(Qt::transparent);
    QCOMPARE(dss::chatShadow(empty, 1.5, 0.55), empty);
}

void TestChatRenderer::paintsMessage()
{
    const QImage image = render(1000);
    // Symbol (Quadrat, Magenta) links in der Kopfzeile
    QCOMPARE(image.pixel(18, int(kTop + 18)), qRgba(255, 0, 255, 255));
    // Name in Rot rechts davon
    const QRect nameArea(int(kLineHeight), int(kTop), 250, int(kLineHeight));
    QVERIFY(inkCount(image, nameArea, [](QRgb c) { return qRed(c) > 180 && qGreen(c) < 60 && qAlpha(c) > 200; }) > 30);
    // Text in Weiss in der ersten Zeile
    const QRect textArea(48, int(kTop + kLineHeight), 60, int(kLineHeight));
    QVERIFY(inkCount(image, textArea, [](QRgb c) { return qRed(c) > 200 && qGreen(c) > 200 && qBlue(c) > 200; }) > 20);
    // Emote (erstes Bild grün) mittig in der Zeile
    QCOMPARE(image.pixel(kEmoteCenter), qRgba(0, 255, 0, 255));
    // GIF in eigener Zeile darunter
    QCOMPARE(image.pixel(78, int(kTop + 2 * kLineHeight + 20)), qRgba(255, 255, 0, 255));
    // Nichts über der Nachricht
    QCOMPARE(inkCount(image, QRect(0, 0, kBoxWidth, int(kTop) - 4), [](QRgb c) { return qAlpha(c) > 0; }), 0);
}

void TestChatRenderer::missingImageLeavesSpace()
{
    // Emote k2 hat kein Bild: Platz frei, kein Text des Namens an seiner Stelle
    const QImage image = render(1000, 0, false);
    const QRect area(150, int(kTop + kLineHeight), 30, int(kLineHeight));
    QCOMPARE(inkCount(image, area, [](QRgb c) { return qAlpha(c) > 0; }), 0);
}

void TestChatRenderer::animatesEmote()
{
    // Gemeinsame Uhr: ab 100 ms zweites Bild, nach 200 ms wieder das erste
    QCOMPARE(render(1000, 150).pixel(kEmoteCenter), qRgba(0, 0, 255, 255));
    QCOMPARE(render(1000, 250).pixel(kEmoteCenter), qRgba(0, 255, 0, 255));
}

void TestChatRenderer::shadowBelowContent()
{
    // 1,85 px unter dem Emote (Unterkante bei 156,15): Schatten nur, wenn er an ist
    const QPoint below(kEmoteCenter.x(), int(kTop + kLineHeight + (kLineHeight + 30) / 2) + 2);
    const QRgb with = render(1000, 0, true).pixel(below);
    QVERIFY2(qAlpha(with) > 10 && qAlpha(with) < 140, qPrintable(QString::number(qAlpha(with))));
    QCOMPARE(qRed(with) + qGreen(with) + qBlue(with), 0);
    QCOMPARE(qAlpha(render(1000, 0, false).pixel(below)), 0);
}

void TestChatRenderer::fadeInAndRise()
{
    // Halbe Einblendzeit: Deckkraft 0,5; alle Nachrichten 1/8 von Höhe plus Abstand tiefer
    const double rise = dss::chatRiseOffset(125, kMessageHeight, kFontSize);
    const QImage image = render(125, 0, false);
    // pixel() gibt bei ARGB32_Premultiplied vormultipliziert: zurück auf volle Farbe
    const QRgb px = qUnpremultiply(image.pixel(kEmoteCenter + QPoint(0, qRound(rise))));
    QVERIFY2(qAbs(qAlpha(px) - 128) <= 3, qPrintable(QString::number(qAlpha(px))));
    QVERIFY2(qGreen(px) > 240 && qRed(px) < 10, qPrintable(QString::number(px, 16)));
    // Ganz am Anfang: unsichtbar
    QCOMPARE(inkCount(render(0, 0, false), image.rect(), [](QRgb c) { return qAlpha(c) > 0; }), 0);
}

void TestChatRenderer::fadeOut()
{
    // Ausblenden ab 2000 ms über 1 s
    const QRgb half = render(2500, 0, false, 2000).pixel(kEmoteCenter);
    QVERIFY2(qAbs(qAlpha(half) - 128) <= 3, qPrintable(QString::number(qAlpha(half))));
    const QImage gone = render(3000, 0, true, 2000);
    QCOMPARE(inkCount(gone, gone.rect(), [](QRgb c) { return qAlpha(c) > 0; }), 0);
    // Ohne Ausblendzeit bleibt sie
    QCOMPARE(render(3600 * 1000, 0, false).pixel(kEmoteCenter), qRgba(0, 255, 0, 255));
}

void TestChatRenderer::nameUsesItsFontFile()
{
    // Name mit SemiBold hat mehr Farbe als mit Regular: Qt wählt die Datei über ihr Gewicht
    const QRect nameArea(int(kLineHeight), int(kTop), 250, int(kLineHeight));
    const auto red = [](QRgb c) { return qRed(c) > 128 && qGreen(c) < 100 && qAlpha(c) > 128; };
    const int semibold = inkCount(render(1000, 0, false), nameArea, red);
    const int regular = inkCount(render(1000, 0, false, std::nullopt, QStringLiteral("media/regular.ttf")), nameArea, red);
    QVERIFY2(semibold > regular * 1.08, qPrintable(QStringLiteral("%1 / %2").arg(semibold).arg(regular)));
}

void TestChatRenderer::ticksOnlyWhileMoving()
{
    ChatRenderer renderer;
    setUp(renderer, 0);
    renderer.setClock([] { return QDateTime::currentMSecsSinceEpoch(); });
    QSignalSpy spy(&renderer, &ChatRenderer::changed);
    // Neue Nachricht: Takt alle 30 ms während des Einblendens
    renderer.setSources({sourceInfo(m_id, 0)});
    QTest::qWait(200);
    QVERIFY2(spy.count() >= 4, qPrintable(QString::number(spy.count())));
    // Alte Nachricht mit stehendem Bild, ohne Ausblenden: nur die Meldung von setSources
    m_images.animated = false;
    renderer.imagesChanged();
    renderer.setSources({sourceInfo(m_id, 10'000)});
    spy.clear();
    QTest::qWait(150);
    QCOMPARE(spy.count(), 0);
    // Animiertes Bild: wieder im Takt
    m_images.animated = true;
    renderer.imagesChanged();
    QTest::qWait(150);
    QVERIFY2(spy.count() >= 3, qPrintable(QString::number(spy.count())));
    // Ausblenden in 100 ms: einmal dorthin, dann im Takt
    m_images.animated = false;
    renderer.setSources({sourceInfo(m_id, 10'000, 10'100)});
    spy.clear();
    QTest::qWait(60);
    QCOMPARE(spy.count(), 0);
    QTest::qWait(200);
    QVERIFY2(spy.count() >= 3, qPrintable(QString::number(spy.count())));
    m_images.animated = true;
}

void TestChatRenderer::throughSourceRenderer()
{
    // Über SourceRenderer und das Bild der Leinwand (overlayimage.h): Kasten an seiner Lage
    SourceRenderer sources;
    setUp(sources.chatRenderer(), 0);
    sources.chatRenderer().setSources({sourceInfo(m_id, 1000)});
    dss::Overlay overlay;
    overlay.id = QUuid::createUuid();
    overlay.width = 640;
    overlay.height = 360;
    dss::Source s = chatSource(true, QStringLiteral("media/semibold.ttf"));
    s.x = 50;
    s.y = 40;
    overlay.sources.append(s);
    const QImage image = dss::renderOverlayImage(sources, overlay);
    QCOMPARE(image.size(), QSize(640, 360));
    QCOMPARE(image.pixel(kEmoteCenter + QPoint(50, 40)), qRgba(0, 255, 0, 255));
    // Andere Quelle ohne Stand: nichts
    overlay.sources[0].id = QUuid::createUuid();
    const QImage empty = dss::renderOverlayImage(sources, overlay);
    QCOMPARE(inkCount(empty, empty.rect(), [](QRgb c) { return qAlpha(c) > 0; }), 0);
}

void TestChatRenderer::overlayImages()
{
    // Bilder des Fensters: echte Dekodierung (EmoteImages), Grösse der Datei, nur Bestelltes
    QImage png(112, 112, QImage::Format_ARGB32);
    png.fill(Qt::red);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    QVERIFY(png.save(&buffer, "PNG"));

    OverlayChatImages images;
    QVERIFY(!images.add(kEmoteUrl, bytes, false)); // nicht bestellt
    const QMap<QString, bool> wanted{{kEmoteUrl, false}, {kGifUrl, true}};
    QCOMPARE(images.takeMissing(wanted), wanted);
    QVERIFY(images.takeMissing(wanted).isEmpty()); // schon bestellt
    QVERIFY(images.add(kEmoteUrl, bytes, false));
    const QImage *frame = images.chatFrame(kEmoteUrl, 0);
    QVERIFY(frame);
    QCOMPARE(frame->size(), QSize(112, 112)); // ungeskaliert, der Zeichner skaliert
    QVERIFY(!images.chatAnimated(kEmoteUrl));
    QVERIFY(images.add(kGifUrl, bytes, true));
    QVERIFY(images.chatFrame(kGifUrl, 0));
    // GIF nicht mehr gezeigt: fällt aus dem Speicher, Emote bleibt
    bool removed = false;
    QVERIFY(images.takeMissing({{kEmoteUrl, false}}, &removed).isEmpty());
    QVERIFY(removed);
    QVERIFY(!images.chatFrame(kGifUrl, 0));
    QVERIFY(images.chatFrame(kEmoteUrl, 0));
    // Wieder gezeigt: wird neu bestellt
    QCOMPARE(images.takeMissing(wanted), (QMap<QString, bool>{{kGifUrl, true}}));
}

void TestChatRenderer::frameCost()
{
    // P16 N2 (M1): Lastprobe als Test. 8 Nachrichten mit animiertem Emote (eigener Takt), die
    // neueste rückt nach (250 ms), die älteste ragt oben aus dem Kasten. 30 Bilder im Takt von 33 ms.
    // Vorher entstand bei jedem Bild der Schatten der ganzen Quelle neu (Debug-Bau 2026-12-02:
    // 104 ms je Bild, davon der Schatten allein siehe qInfo); jetzt nur das Bild einer neuen oder
    // geänderten Nachricht.
    dss::Source s = chatSource(true, QStringLiteral("media/semibold.ttf"));
    s.width = kFullWidth;
    s.height = kFullHeight;
    const auto paintAt = [&s](const ChatRenderer &renderer) {
        QImage image(kFullWidth, kFullHeight, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        renderer.paint(&p, s);
        p.end();
        return image;
    };
    // Frischer Zeichner zur Uhr clockMs: zeichnet jede Nachricht neu (Vergleich mit dem Zwischenspeicher)
    const auto fresh = [&](qint64 clockMs) {
        qint64 freshClock = 0;
        ChatRenderer renderer;
        setUp(renderer, 0);
        renderer.setClock([&freshClock] { return freshClock; });
        renderer.setSources({fullSourceInfo(m_id, 8, 0)});
        freshClock = clockMs;
        return paintAt(renderer);
    };

    qint64 clock = 0;
    ChatRenderer renderer;
    setUp(renderer, 0);
    renderer.setClock([&clock] { return clock; });
    renderer.setSources({fullSourceInfo(m_id, 8, 0)});
    constexpr int kFrames = 30;
    // Erstes Bild in Ruhe: Nachrücken auf ganze Pixel gerundet 0 (vor dem Ende der 250 ms)
    int riseFrames = 0;
    while (std::lround(dss::chatRiseOffset(riseFrames * 33, kMessageHeight, kFontSize)) != 0)
        ++riseFrames;
    QVERIFY(riseFrames >= 4 && riseFrames + 2 < kFrames);
    QList<int> drawn;
    QElapsedTimer timer;
    qint64 restNs = 0;
    qint64 firstNs = 0;
    QImage last;
    for (int i = 0; i < kFrames; ++i) {
        clock = i * 33;
        timer.start();
        const QImage image = paintAt(renderer);
        last = image;
        if (i == 0)
            firstNs = timer.nsecsElapsed();
        if (i > riseFrames)
            restNs += timer.nsecsElapsed();
        drawn.append(renderer.messageImagesDrawn());
        // In Ruhe gleich wie frisch gezeichnet (erstes Bild in Ruhe und das letzte)
        if (i == riseFrames || i == kFrames - 1)
            QCOMPARE(image, fresh(clock));
    }
    const double restMs = double(restNs) / 1e6 / (kFrames - riseFrames - 1);
    // Schatten über das ganze Bild der Quelle, wie vorher bei jedem Bild; gleich wie ohne Beschränkung
    // auf den Bereich mit Inhalt
    timer.start();
    const QImage wholeShadow = dss::chatShadow(last, dss::chatlayout::kShadowBlur / 2, dss::chatlayout::kShadowAlpha);
    const double shadowMs = double(timer.nsecsElapsed()) / 1e6;
    QCOMPARE(wholeShadow, denseShadow(last, dss::chatlayout::kShadowBlur / 2, dss::chatlayout::kShadowAlpha));
    qInfo("Chat 520 x 1000: erstes Bild mit %d Bildern je Nachricht %.2f ms", drawn.first(), double(firstNs) / 1e6);
    qInfo("Chat 520 x 1000, 8 Nachrichten: %.2f ms je Bild ohne Nachrücken, Bilder je Nachricht neu gezeichnet: "
          "%d beim ersten Bild, %d bis Bild %d, %d beim ersten Bild in Ruhe, danach %d; "
          "Schatten der ganzen Quelle (wie vorher je Bild): %.2f ms",
          restMs, drawn.first(), drawn.at(riseFrames - 1) - drawn.first(), riseFrames - 1,
          drawn.at(riseFrames) - drawn.at(riseFrames - 1), drawn.last() - drawn.at(riseFrames), shadowMs);
    QVERIFY(!wholeShadow.isNull());
    // Erstes Bild: jede sichtbare Nachricht einmal (die neueste ist mit Alter 0 noch unsichtbar)
    QCOMPARE(drawn.first(), 7);
    // Während des Nachrückens nur die neueste, sobald sie sichtbar wird (nicht je Bild, obwohl sie
    // von unten in den Kasten kommt und die oberste ihn oben verlässt)
    QCOMPARE(drawn.at(riseFrames - 1), drawn.first() + 1);
    // In Ruhe höchstens die angeschnittenen neu (genauer Anschnitt für den Schatten): oben die
    // älteste, unten die neueste (ihr Rand für den Schatten ragt über den Kasten)
    QVERIFY2(drawn.at(riseFrames) - drawn.at(riseFrames - 1) <= 2, qPrintable(QString::number(drawn.at(riseFrames))));
    // Danach kein neues Bild einer Nachricht, obwohl das Emote animiert ist und jedes Bild anders aussieht
    QCOMPARE(drawn.last(), drawn.at(riseFrames));

    // Ein Bild kommt oder geht, das keine Nachricht betrifft (im Fenster jedes geladene und jedes
    // verworfene GIF): keine Nachricht neu
    const int settled = renderer.messageImagesDrawn();
    renderer.imagesChanged();
    paintAt(renderer);
    QCOMPARE(renderer.messageImagesDrawn(), settled);
    // Das Emote steht jetzt (anderes Bild für alle Nachrichten): jede sichtbare neu, wie frisch
    m_images.animated = false;
    renderer.imagesChanged();
    const QImage still = paintAt(renderer);
    const int changedImages = renderer.messageImagesDrawn() - settled;
    QVERIFY2(changedImages >= 7 && changedImages <= 8, qPrintable(QString::number(changedImages)));
    QCOMPARE(still, fresh(clock));
    m_images.animated = true;
    renderer.imagesChanged();
    QCOMPARE(paintAt(renderer), fresh(clock));
    // Neue Nachricht im Stand (twitch:8, die älteste fällt weg): Die anderen rücken um Höhe plus
    // Abstand (134,9 px, gebrochen) hoch. Während des Nachrückens nur das Bild der neuen Nachricht
    // neu, in Ruhe jede einmal genau (anderer Bruchteil), danach keine mehr.
    dss::ChatSourceInfo next = fullSourceInfo(m_id, 9, 0);
    next.messages.removeFirst();
    const int before = renderer.messageImagesDrawn();
    clock = 2000;
    renderer.setSources({next});
    for (int i = 1; i < riseFrames; ++i) {
        clock = 2000 + i * 33;
        paintAt(renderer);
    }
    const int rising = renderer.messageImagesDrawn() - before;
    // In Ruhe je Bild höchstens 2 wieder genau (keine Lücke); der Takt läuft, bis alle genau sind
    QSignalSpy ticks(&renderer, &ChatRenderer::changed);
    QList<int> perPaint;
    QImage rest;
    for (int i = 0; i < 8; ++i) {
        clock = 2400 + i * 33;
        const int count = renderer.messageImagesDrawn();
        rest = paintAt(renderer);
        perPaint.append(renderer.messageImagesDrawn() - count);
    }
    const int atRest = renderer.messageImagesDrawn() - before - rising;
    QStringList counts;
    for (int n : std::as_const(perPaint))
        counts.append(QString::number(n));
    qInfo("Neue Nachricht: %d Bilder je Nachricht neu während des Nachrückens, in Ruhe je Bild %s",
          rising, qPrintable(counts.join(QStringLiteral(", "))));
    QVERIFY2(rising <= 2, qPrintable(QString::number(rising)));
    QVERIFY2(atRest >= 7 && atRest <= 8, qPrintable(QString::number(atRest)));
    for (int n : std::as_const(perPaint))
        QVERIFY2(n <= 2, qPrintable(QString::number(n)));
    QCOMPARE(perPaint.last(), 0);
    QTRY_VERIFY(ticks.count() >= 1); // paint hat den Takt gestellt, solange Bilder ungenau waren
    // In Ruhe gleich wie frisch gezeichnet
    qint64 freshClock = 2000;
    ChatRenderer other;
    setUp(other, 0);
    other.setClock([&freshClock] { return freshClock; });
    other.setSources({next});
    freshClock = clock;
    QCOMPARE(rest, paintAt(other));
}

int main(int argc, char **argv)
{
    // Ohne Fenster (Regel 9): Zeichnen auf QImage
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    TestChatRenderer test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_chatzeichner.moc"
