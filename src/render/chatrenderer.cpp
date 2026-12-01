#include "chatrenderer.h"

#include "chatfeed.h"
#include "chatlayout.h"
#include "windowedit.h"

#include <QFontDatabase>
#include <QtEndian>
#include <QImageReader>
#include <QPainter>
#include <QRawFont>

#include <algorithm>
#include <climits>
#include <cmath>
#include <vector>

// Quellen:
//   QFontDatabase::addApplicationFont: https://doc.qt.io/qt-6.8/qfontdatabase.html#addApplicationFont
//   QRawFont::weight, QRawFont::style: https://doc.qt.io/qt-6.8/qrawfont.html
//   QImageReader::setScaledSize (SVG über das Bildformat-Plugin): https://doc.qt.io/qt-6.8/qimagereader.html#setScaledSize
//   QImage::scaled mit Qt::SmoothTransformation: https://doc.qt.io/qt-6.8/qimage.html#scaled
//   QPainter::setOpacity: https://doc.qt.io/qt-6.8/qpainter.html#setOpacity
//   Schatten im Canvas, Standardabweichung = shadowBlur / 2 (Wissen, ohne Netz nicht nachgelesen;
//     A7 prüft es an der Seite): https://html.spec.whatwg.org/multipage/canvas.html#shadows

namespace {

// Skalierte Bilder höchstens so viele Bytes (Emotes und GIFs in der Grösse der Zeile)
constexpr qint64 kScaledCacheBytes = 32 * 1024 * 1024;

QFont makeFont(const QString &family, int weight, bool italic, int pixelSize)
{
    QFont f(family);
    f.setPixelSize(pixelSize);
    f.setWeight(static_cast<QFont::Weight>(weight));
    f.setItalic(italic);
    // Ohne Hinting wie die Art text (sourcerenderer.cpp) und wie der Kern misst
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

} // namespace

ChatRenderer::ChatRenderer(QObject *parent) : QObject(parent)
{
    m_started.start();
    m_clock = [this] { return m_started.elapsed(); };
    m_scaled.setMaxCost(kScaledCacheBytes);
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &ChatRenderer::onTick);
}

void ChatRenderer::setDataDir(const QString &dir)
{
    if (dir == m_dataDir)
        return;
    m_dataDir = dir;
    m_fonts.clear();
    emit changed();
}

void ChatRenderer::setSymbolFiles(const QString &twitch, const QString &youtube)
{
    m_twitchSymbol = twitch;
    m_youtubeSymbol = youtube;
    m_symbols.clear();
    emit changed();
}

void ChatRenderer::setImages(const ChatImageSource *images)
{
    m_images = images;
    imagesChanged();
}

void ChatRenderer::setClock(std::function<qint64()> clock)
{
    m_clock = std::move(clock);
}

void ChatRenderer::setSources(const QList<dss::ChatSourceInfo> &sources)
{
    m_sources.clear();
    for (const dss::ChatSourceInfo &s : sources)
        m_sources.insert(s.source, s);
    m_received = m_clock();
    schedule();
    emit changed();
}

QMap<QString, bool> ChatRenderer::imageUrls() const
{
    QMap<QString, bool> urls;
    for (const dss::ChatSourceInfo &s : m_sources) {
        for (const dss::ChatMessageInfo &m : s.messages) {
            for (const dss::ChatLineInfo &line : m.lines) {
                for (const dss::ChatRunInfo &run : line.runs) {
                    if (!run.emote.isEmpty() && s.images.contains(run.emote))
                        urls.insert(s.images.value(run.emote), false);
                }
            }
            for (const dss::ChatGifInfo &g : m.gifs) {
                if (s.images.contains(g.gif))
                    urls.insert(s.images.value(g.gif), true);
            }
        }
    }
    return urls;
}

void ChatRenderer::imagesChanged()
{
    m_scaled.clear(); // die Zeiger der Bilder gelten nicht mehr
    schedule();
    emit changed();
}

qint64 ChatRenderer::age(const dss::ChatMessageInfo &message) const
{
    return message.ageMs + (m_clock() - m_received);
}

void ChatRenderer::schedule()
{
    // Takt nur, solange sich etwas bewegt (Einblenden, Nachrücken, Ausblenden, animierte Bilder);
    // sonst einmal zum Beginn des nächsten Ausblendens.
    bool moving = false;
    qint64 next = -1;
    for (const dss::ChatSourceInfo &s : std::as_const(m_sources)) {
        for (const dss::ChatMessageInfo &m : s.messages) {
            const qint64 a = age(m);
            if (a < dss::chatfeed::kFadeInMs)
                moving = true;
            if (m.fadeAtMs) {
                const qint64 fadeAt = *m.fadeAtMs;
                if (a >= fadeAt && a < fadeAt + dss::chatfeed::kFadeOutMs)
                    moving = true;
                else if (a < fadeAt && (next < 0 || fadeAt - a < next))
                    next = fadeAt - a;
            }
        }
        if (!moving && m_images) {
            for (const QString &url : std::as_const(s.images)) {
                if (m_images->chatAnimated(url)) {
                    moving = true;
                    break;
                }
            }
        }
    }
    if (moving)
        m_timer.start(kTickMs);
    else if (next >= 0)
        m_timer.start(int(std::clamp<qint64>(next, 1, INT_MAX)));
    else
        m_timer.stop();
}

void ChatRenderer::onTick()
{
    emit changed();
    schedule();
}

const ChatRenderer::FontEntry *ChatRenderer::font(const QString &reference) const
{
    auto it = m_fonts.find(reference);
    if (it == m_fonts.end()) {
        FontEntry entry;
        const QString path = m_dataDir + QLatin1Char('/') + reference;
        const int id = m_dataDir.isEmpty() || reference.isEmpty() ? -1 : QFontDatabase::addApplicationFont(path);
        const QStringList families = id < 0 ? QStringList() : QFontDatabase::applicationFontFamilies(id);
        if (families.isEmpty()) {
            if (!m_dataDir.isEmpty())
                qWarning("Chat-Quelle: Schrift nicht lesbar: %s", qPrintable(path));
        } else {
            // Gewicht und Stil aus der Datei: Text und Name können Dateien derselben Familie sein
            // (Be Vietnam Pro Regular und SemiBold), Qt wählt die Datei über das Gewicht.
            // Gewicht (usWeightClass, Byte 4) und kursiv (fsSelection Bit 0, Byte 62) aus der
            // Tabelle OS/2; QRawFont::weight() gab für Regular und SemiBold dasselbe (tst_chatzeichner).
            // https://learn.microsoft.com/en-us/typography/opentype/spec/os2
            const QByteArray os2 = QRawFont(path, 12).fontTable("OS/2");
            entry.family = families.first();
            if (os2.size() >= 64) {
                entry.weight = qFromBigEndian<quint16>(os2.constData() + 4);
                entry.italic = (qFromBigEndian<quint16>(os2.constData() + 62) & 1) != 0;
            }
        }
        it = m_fonts.insert(reference, entry);
    }
    return it->family.isEmpty() ? nullptr : &*it;
}

const ChatRenderer::SymbolEntry &ChatRenderer::symbol(const QString &platform, double iconSize) const
{
    const QString key = platform + QLatin1Char('/') + QString::number(iconSize);
    auto it = m_symbols.find(key);
    if (it != m_symbols.end())
        return *it;
    const bool youtube = platform == QLatin1String("youtube");
    const QString path = youtube ? m_youtubeSymbol : m_twitchSymbol;
    SymbolEntry entry;
    QImageReader reader(path);
    entry.rect = dss::chatIconRect(iconSize, reader.size(), youtube);
    if (!entry.rect.isEmpty()) {
        reader.setScaledSize(entry.rect.size().toSize().expandedTo(QSize(1, 1)));
        entry.image = reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    if (entry.image.isNull() && !path.isEmpty())
        qWarning("Chat-Quelle: Symbol nicht lesbar: %s", qPrintable(path));
    return *m_symbols.insert(key, entry);
}

const QImage *ChatRenderer::scaled(const QImage *frame, const QSizeF &size) const
{
    const QSize target = size.toSize().expandedTo(QSize(1, 1));
    if (frame->size() == target)
        return frame;
    // Schlüssel: Bild (Zeiger, gültig bis imagesChanged) und Zielgrösse
    const QString key = QString::number(quintptr(frame), 16) + QLatin1Char('/') + QString::number(target.width())
                        + QLatin1Char('x') + QString::number(target.height());
    if (const QImage *cached = m_scaled.object(key))
        return cached;
    auto *image = new QImage(frame->scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    const qint64 cost = image->sizeInBytes();
    if (!m_scaled.insert(key, image, cost))
        return frame; // grösser als der ganze Speicher: ungeskaliert zeichnen
    return m_scaled.object(key);
}

void ChatRenderer::drawImage(QPainter *painter, const QString &url, const QRectF &rect, qint64 clockMs) const
{
    // Fehlt das Bild noch, bleibt der Platz frei (docs/08, «Chat-Quelle»: einheitlich in beiden
    // Zeichnern; der Name des Emotes wäre oft breiter als sein Platz)
    const QImage *frame = m_images && !url.isEmpty() ? m_images->chatFrame(url, clockMs) : nullptr;
    if (!frame || frame->isNull() || rect.isEmpty())
        return;
    painter->drawImage(rect, *scaled(frame, rect.size()));
}

void ChatRenderer::paint(QPainter *painter, const dss::Source &source) const
{
    const auto it = m_sources.constFind(source.id);
    if (it == m_sources.cend() || it->messages.isEmpty() || source.width <= 0 || source.height <= 0)
        return;
    const dss::ChatProperties &p = source.chat;
    const FontEntry *textEntry = font(p.fontFile);
    const FontEntry *nameEntry = font(p.nameFontFile);
    if (!textEntry || !nameEntry)
        return;
    const QFont textFont = makeFont(textEntry->family, textEntry->weight, textEntry->italic, p.fontSize);
    const QFont nameFont = makeFont(nameEntry->family, nameEntry->weight, nameEntry->italic, p.fontSize);
    int r = 255, g = 255, b = 255, a = 255;
    dss::colorParts(p.textColor, &r, &g, &b, &a);
    const QColor textColor(r, g, b, a);
    const qint64 clock = m_clock();

    // Text, Namen, Emotes und GIFs auf eine Ebene in Pixeln des Overlays; aus ihr entsteht der
    // Schatten (getrennte Unschärfe der Alpha-Maske, Plan 4.1). Symbole ohne Schatten darüber.
    QImage layer(source.width, source.height, QImage::Format_ARGB32_Premultiplied);
    layer.fill(Qt::transparent);
    struct Icon
    {
        QImage image;
        QRectF rect;
        double opacity;
    };
    QList<Icon> icons;
    {
        QPainter lp(&layer);
        lp.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
        const dss::ChatMessageInfo &newest = it->messages.constLast();
        const double rise = dss::chatRiseOffset(age(newest), newest.height, p.fontSize);
        for (const dss::ChatMessageInfo &m : it->messages) {
            const qint64 messageAge = age(m);
            const int fadeAfterS = m.fadeAtMs ? int(*m.fadeAtMs / 1000) : 0;
            const double opacity = dss::chatMessageOpacity(0, messageAge, fadeAfterS);
            const double top = m.top + rise;
            if (opacity <= 0 || top >= source.height || top + m.height <= 0)
                continue;
            if (m.icon) {
                const SymbolEntry &s = symbol(m.platform, m.iconSize);
                if (!s.image.isNull())
                    icons.append({s.image, s.rect.translated(0, top), opacity});
            }
            lp.save();
            lp.setOpacity(opacity);
            lp.translate(0, top);
            lp.setFont(nameFont);
            lp.setPen(QColor::fromString(m.nameColor));
            lp.drawText(QPointF(m.nameX, m.nameBaseline), m.name);
            lp.setFont(textFont);
            lp.setPen(textColor);
            for (const dss::ChatLineInfo &line : m.lines) {
                for (const dss::ChatRunInfo &run : line.runs) {
                    if (run.emote.isEmpty()) {
                        lp.drawText(QPointF(run.x, line.y + m.textBaseline), run.text);
                    } else {
                        // Emote senkrecht mittig in der Zeile; Zero-Width hat schon die Lage des
                        // vorigen Emotes und kommt danach, also darüber
                        const QRectF rect(run.x, line.y + (m.lineHeight - run.height) / 2, run.width, run.height);
                        drawImage(&lp, it->images.value(run.emote), rect, clock);
                    }
                }
            }
            for (const dss::ChatGifInfo &gif : m.gifs)
                drawImage(&lp, it->images.value(gif.gif), QRectF(gif.x, gif.y, gif.width, gif.height), clock);
            lp.restore();
        }
    }

    painter->save();
    painter->setClipRect(QRectF(0, 0, source.width, source.height), Qt::IntersectClip);
    if (p.shadow) {
        const QImage shadow = dss::chatShadow(layer, dss::chatlayout::kShadowBlur / 2, dss::chatlayout::kShadowAlpha);
        painter->drawImage(QPointF(0, dss::chatlayout::kShadowOffsetY), shadow);
    }
    painter->drawImage(QPointF(0, 0), layer);
    const double opacity = painter->opacity();
    for (const Icon &icon : std::as_const(icons)) {
        painter->setOpacity(opacity * icon.opacity);
        painter->drawImage(icon.rect, icon.image);
    }
    painter->restore();
}

namespace dss {

QImage chatShadow(const QImage &content, double sigma, double alpha)
{
    const QImage src = content.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int w = src.width();
    const int h = src.height();
    QImage out(w, h, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    if (w <= 0 || h <= 0)
        return out;

    std::vector<float> mask(size_t(w) * h);
    for (int y = 0; y < h; ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        for (int x = 0; x < w; ++x)
            mask[size_t(y) * w + x] = float(qAlpha(line[x]));
    }
    if (sigma > 0) {
        // Gauss-Kern, Radius 3 σ, Summe 1; ausserhalb des Bildes ist es durchsichtig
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
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                float v = 0;
                for (int i = std::max(-radius, -x); i <= std::min(radius, w - 1 - x); ++i)
                    v += kernel[size_t(i + radius)] * mask[size_t(y) * w + x + i];
                tmp[size_t(y) * w + x] = v;
            }
        }
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                float v = 0;
                for (int i = std::max(-radius, -y); i <= std::min(radius, h - 1 - y); ++i)
                    v += kernel[size_t(i + radius)] * tmp[size_t(y + i) * w + x];
                mask[size_t(y) * w + x] = v;
            }
        }
    }
    for (int y = 0; y < h; ++y) {
        auto *line = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const int value = std::clamp(int(std::lround(mask[size_t(y) * w + x] * alpha)), 0, 255);
            line[x] = qRgba(0, 0, 0, value); // Schwarz, vormultipliziert
        }
    }
    return out;
}

} // namespace dss
