#include "chatrenderer.h"

#include "chatfeed.h"
#include "chatlayout.h"
#include "windowedit.h"

#include <QFontDatabase>
#include <QtEndian>
#include <QImageReader>
#include <QPainter>
#include <QRawFont>
#include <QSet>

#include <algorithm>
#include <climits>
#include <cmath>
#include <limits>
#include <optional>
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
// In Ruhe je Quelle und Bild der Leinwand höchstens so viele Nachrichten genau neu zeichnen
constexpr int kRefinePerPaint = 2;
// Schatten animierter Bilder (je Bild der Animation und Lage) höchstens so viele Bytes
constexpr qint64 kImageShadowCacheBytes = 16 * 1024 * 1024;

// Schatten wie im Canvas: Standardabweichung = halbe Unschärfe
constexpr double kShadowSigma = dss::chatlayout::kShadowBlur / 2;
// Rand der Bilder je Nachricht: Reichweite der Unschärfe (3 σ, wie chatShadow) und 4 px für Kanten
// von Schrift und Bildern, die über den Kasten der Nachricht ragen
const int kPad = std::max(1, int(std::ceil(3 * kShadowSigma))) + 4;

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
    m_imageShadows.setMaxCost(kImageShadowCacheBytes);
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
    m_cache.clear();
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
    // Bilder von Nachrichten und Quellen, die nicht mehr im Stand sind, weg
    for (auto c = m_cache.begin(); c != m_cache.end();) {
        const auto s = m_sources.constFind(c.key());
        if (s == m_sources.cend()) {
            c = m_cache.erase(c);
            continue;
        }
        QSet<QString> ids;
        for (const dss::ChatMessageInfo &m : s->messages)
            ids.insert(m.id);
        c->messages.removeIf([&ids](QHash<QString, MessageImage>::iterator e) { return !ids.contains(e.key()); });
        ++c;
    }
    m_received = m_clock();
    schedule();
    // Läuft der Takt, zeigt ihn der nächste (höchstens kTickMs später; eine neue Nachricht beginnt
    // unsichtbar). Sonst zeichnete die Leinwand bei 20 Nachrichten/s je Quelle 20 Mal mehr (P16 N2).
    if (m_nextTick < 0)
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
    m_imageShadows.clear();
    // Die Bilder je Nachricht bleiben: jede prüft beim Zeichnen ihre Bilder (imageState). Das
    // Fenster meldet jedes geladene und jedes verworfene GIF (P16 N2: vorher alles neu, bei 20
    // Nachrichten/s mehrmals je Sekunde)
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
    if (moving) {
        // Feste Zeitpunkte im Abstand kTickMs (P16 N2): ein neuer Stand (bei 20 Nachrichten/s alle
        // 50 ms) schiebt den nächsten Takt nicht mehr hinaus; liegt er weiter als einen Takt
        // zurück, beginnt der Takt neu
        const qint64 now = m_started.elapsed();
        if (m_nextTick < 0 || m_nextTick < now - kTickMs)
            m_nextTick = now + kTickMs;
        m_timer.start(int(std::max<qint64>(m_nextTick - now, 0)));
        return;
    }
    m_nextTick = -1;
    if (next >= 0)
        m_timer.start(int(std::clamp<qint64>(next, 1, INT_MAX)));
    else
        m_timer.stop();
}

void ChatRenderer::onTick()
{
    if (m_nextTick >= 0)
        m_nextTick += kTickMs;
    m_refinePending = false; // setzt paint wieder, solange Bilder ungenau sind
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

QList<const QImage *> ChatRenderer::imageState(const dss::ChatSourceInfo &info, const dss::ChatMessageInfo &message) const
{
    // Ein Eintrag je Bild der Nachricht (Emotes, dann GIFs): das stehende Bild, das gezeichnet würde
    // (nullptr = fehlt), animiert die Marke. Gleicher Zeiger zur gleichen Adresse = gleiches Bild,
    // auch wenn es verworfen und neu geladen wurde.
    static const QImage animatedMark;
    QList<const QImage *> state;
    const auto add = [&](const QString &key) {
        const QString url = info.images.value(key);
        if (!m_images || url.isEmpty())
            state.append(nullptr);
        else if (m_images->chatAnimated(url))
            state.append(&animatedMark);
        else
            state.append(m_images->chatFrame(url, 0));
    };
    for (const dss::ChatLineInfo &line : message.lines) {
        for (const dss::ChatRunInfo &run : line.runs) {
            if (!run.emote.isEmpty())
                add(run.emote);
        }
    }
    for (const dss::ChatGifInfo &gif : message.gifs)
        add(gif.gif);
    return state;
}

const ChatRenderer::MessageImage &ChatRenderer::messageImage(SourceCache &cache, const dss::ChatSourceInfo &info,
                                                             const dss::ChatMessageInfo &message, int rise,
                                                             const Fonts &fonts, int *refineBudget) const
{
    // Lage im Kasten: ganze Pixel (Oberkante abgerundet plus Nachrücken) und der Bruchteil, der im
    // Bild bleibt; so liegt jedes Pixel wie beim Zeichnen direkt auf die Ebene
    dss::ChatMessageInfo key = message;
    key.top = 0;
    key.ageMs = 0;
    key.fadeAtMs.reset();
    const int floorTop = int(std::floor(message.top)) + rise;
    const double frac = message.top - std::floor(message.top);
    const double top = message.top + rise;
    const QSize size(cache.size.width() + 2 * kPad, int(std::ceil(frac + message.height)) + 2 * kPad);
    // Kasten der Quelle im Bild: der Inhalt ausserhalb wirft keinen Schatten (wie die eine Ebene
    // bisher und der Filter der Seite). Für Nachrichten ganz im Kasten unabhängig von der Lage.
    const QRect clip = QRect(kPad, kPad - floorTop, cache.size.width(), cache.size.height()).intersected(QRect(QPoint(), size));
    const QList<const QImage *> images = imageState(info, message);
    const auto found = cache.messages.constFind(message.id);
    if (found != cache.messages.cend() && found->info == key && found->images == images) {
        if (found->frac == frac && found->clip == clip)
            return *found;
        // Während des Nachrückens bleibt das Bild, auch wenn der Bruchteil anders ist: Mit jeder neuen
        // Nachricht rücken die Oberkanten um Höhe plus Abstand (meist gebrochen), bei 20 Nachrichten/s
        // wäre sonst jedes Bild jeder Nachricht neu. paint setzt es auf den nächsten ganzen Pixel
        // (höchstens 0,5 px daneben); in Ruhe wird es genau gezeichnet. Nur, wenn es alles enthält,
        // was jetzt im Kasten liegt (Kasten relativ zur Nachricht, ±1 px wegen der Rundung).
        const double visibleTop = std::max(-top, double(-kPad));
        const double visibleBottom = std::min(cache.size.height() - top, message.height + kPad);
        const bool covers = std::max(found->boxTop, double(-kPad)) <= visibleTop + 1
                            && std::min(found->boxBottom, message.height + kPad) >= visibleBottom - 1;
        if (covers && rise != 0)
            return *found;
        // In Ruhe je Bild der Leinwand höchstens *refineBudget genau: Nach jeder neuen Nachricht sind
        // alle Bilder ungenau, alle auf einmal gäben eine Lücke (bei 1,9 Nachrichten/s bis 235 ms);
        // die anderen folgen in den nächsten Bildern (paint stellt den Takt)
        if (covers && *refineBudget <= 0) {
            m_refinePending = true;
            return *found;
        }
        if (covers)
            --*refineBudget;
    }

    // Während des Nachrückens ohne Anschnitt: so enthält das Bild jede spätere Lage (die neueste
    // Nachricht kommt von unten oder bei «oben» von oben in den Kasten); in Ruhe mit dem genauen Anschnitt
    const bool whole = rise != 0;
    MessageImage &image = cache.messages[message.id];
    image.info = key;
    image.images = images;
    image.frac = frac;
    image.clip = whole ? QRect(kPad, 0, cache.size.width(), size.height()) : clip; // waagrecht wie in Ruhe
    image.boxTop = whole ? -std::numeric_limits<double>::infinity() : -top;
    image.boxBottom = whole ? std::numeric_limits<double>::infinity() : cache.size.height() - top;
    image.moving.clear();
    image.content = QImage(size, QImage::Format_ARGB32_Premultiplied);
    image.content.fill(Qt::transparent);
    {
        QPainter lp(&image.content);
        lp.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
        lp.setClipRect(image.clip);
        lp.translate(kPad, kPad + frac);
        lp.setFont(fonts.name);
        lp.setPen(QColor::fromString(message.nameColor));
        lp.drawText(QPointF(message.nameX, message.nameBaseline), message.name);
        lp.setFont(fonts.text);
        lp.setPen(fonts.textColor);
        // Animierte Bilder zeichnet paint je Bild; ein Zero-Width über einem animierten Emote auch,
        // damit es darüber bleibt
        const auto animated = [this](const QString &url) { return m_images && !url.isEmpty() && m_images->chatAnimated(url); };
        for (const dss::ChatLineInfo &line : message.lines) {
            bool previousMoving = false;
            for (const dss::ChatRunInfo &run : line.runs) {
                if (run.emote.isEmpty()) {
                    lp.drawText(QPointF(run.x, line.y + message.textBaseline), run.text);
                    continue;
                }
                // Emote senkrecht mittig in der Zeile; Zero-Width hat schon die Lage des vorigen
                // Emotes und kommt danach, also darüber
                const QRectF rect(run.x, line.y + (message.lineHeight - run.height) / 2, run.width, run.height);
                const QString url = info.images.value(run.emote);
                previousMoving = animated(url) || (run.overlay && previousMoving);
                if (previousMoving)
                    image.moving.append({url, rect});
                else
                    drawImage(&lp, url, rect, 0);
            }
        }
        for (const dss::ChatGifInfo &gif : message.gifs) {
            const QRectF rect(gif.x, gif.y, gif.width, gif.height);
            const QString url = info.images.value(gif.gif);
            if (animated(url))
                image.moving.append({url, rect});
            else
                drawImage(&lp, url, rect, 0);
        }
    }
    image.shadow = cache.chat.shadow ? dss::chatShadow(image.content, kShadowSigma, dss::chatlayout::kShadowAlpha) : QImage();
    ++m_messageImagesDrawn;
    return image;
}

QImage ChatRenderer::imageShadow(const QImage *frame, const QRectF &rect) const
{
    // Schatten eines animierten Bildes an seiner Lage (Bruchteil im Bild), Ursprung (−kPad, −kPad)
    // ab den abgerundeten Ecken; je Bild der Animation einmal
    const QPointF frac(rect.x() - std::floor(rect.x()), rect.y() - std::floor(rect.y()));
    const QString key = QString::number(quintptr(frame), 16) + QLatin1Char('/') + QString::number(rect.width())
                        + QLatin1Char('x') + QString::number(rect.height()) + QLatin1Char('+')
                        + QString::number(frac.x()) + QLatin1Char('+') + QString::number(frac.y());
    if (const QImage *cached = m_imageShadows.object(key))
        return *cached; // geteilt, ohne Kopie der Pixel
    QImage content(int(std::ceil(frac.x() + rect.width())) + 2 * kPad, int(std::ceil(frac.y() + rect.height())) + 2 * kPad,
                   QImage::Format_ARGB32_Premultiplied);
    content.fill(Qt::transparent);
    {
        QPainter p(&content);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        p.drawImage(QRectF(QPointF(kPad, kPad) + frac, rect.size()), *scaled(frame, rect.size()));
    }
    const QImage shadow = dss::chatShadow(content, kShadowSigma, dss::chatlayout::kShadowAlpha);
    m_imageShadows.insert(key, new QImage(shadow), shadow.sizeInBytes()); // grösser als der Speicher: nicht behalten
    return shadow;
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
    int r = 255, g = 255, b = 255, a = 255;
    dss::colorParts(p.textColor, &r, &g, &b, &a);
    const Fonts fonts{makeFont(textEntry->family, textEntry->weight, textEntry->italic, p.fontSize),
                      makeFont(nameEntry->family, nameEntry->weight, nameEntry->italic, p.fontSize),
                      QColor(r, g, b, a)};
    const qint64 clock = m_clock();

    // Andere Eigenschaften oder Grösse: alle Bilder der Quelle neu
    SourceCache &cache = m_cache[source.id];
    const QSize size(source.width, source.height);
    if (cache.chat != p || cache.size != size) {
        cache.chat = p;
        cache.size = size;
        cache.messages.clear();
    }

    // Text, Namen, Emotes und GIFs auf eine Ebene in Pixeln des Overlays, ihre Schatten (getrennte
    // Unschärfe der Alpha-Maske, Plan 4.1) auf eine zweite; Symbole ohne Schatten darüber.
    QImage layer(size, QImage::Format_ARGB32_Premultiplied);
    layer.fill(Qt::transparent);
    QImage shadowLayer;
    if (p.shadow) {
        shadowLayer = QImage(size, QImage::Format_ARGB32_Premultiplied);
        shadowLayer.fill(Qt::transparent);
    }
    struct Icon
    {
        QImage image;
        QRectF rect;
        double opacity;
    };
    QList<Icon> icons;
    {
        QPainter lp(&layer);
        lp.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        int refineBudget = kRefinePerPaint;
        std::optional<QPainter> sp;
        if (p.shadow)
            sp.emplace(&shadowLayer);
        const dss::ChatMessageInfo &newest = it->messages.constLast();
        // Nachrücken auf ganzen Pixeln: so bleibt das Bild jeder Nachricht gültig (P16 N2)
        const int rise = int(std::lround(dss::chatRiseOffset(age(newest), newest.height, p.fontSize, p.newestAt)));
        for (const dss::ChatMessageInfo &m : it->messages) {
            const qint64 messageAge = age(m);
            const int fadeAfterS = m.fadeAtMs ? int(*m.fadeAtMs / 1000) : 0;
            const double opacity = dss::chatMessageOpacity(0, messageAge, fadeAfterS);
            const double top = m.top + rise;
            if (opacity <= 0 || top >= source.height || top + m.height <= 0)
                continue;
            // Oberkante, an der das Bild liegt: genau top, solange sein Bruchteil stimmt (immer in Ruhe)
            const MessageImage &image = messageImage(cache, *it, m, rise, fonts, &refineBudget);
            const int imageTop = int(std::lround(top - image.frac));
            const QPoint origin(-kPad, imageTop - kPad);
            if (m.icon) {
                const SymbolEntry &s = symbol(m.platform, m.iconSize);
                if (!s.image.isNull())
                    icons.append({s.image, s.rect.translated(0, imageTop + image.frac), opacity});
            }
            lp.setOpacity(opacity);
            lp.drawImage(origin, image.content);
            if (sp) {
                sp->setOpacity(opacity);
                sp->drawImage(origin, image.shadow);
            }
            for (const MovingImage &moving : image.moving) {
                const QImage *frame = m_images ? m_images->chatFrame(moving.url, clock) : nullptr;
                if (!frame || frame->isNull())
                    continue;
                const QRectF rect = moving.rect.translated(0, imageTop + image.frac);
                if (sp) {
                    const QPoint at(int(std::floor(rect.x())) - kPad, int(std::floor(rect.y())) - kPad);
                    sp->drawImage(at, imageShadow(frame, rect));
                }
                lp.drawImage(rect, *scaled(frame, rect.size()));
            }
        }
    }

    painter->save();
    painter->setClipRect(QRectF(0, 0, source.width, source.height), Qt::IntersectClip);
    if (p.shadow)
        painter->drawImage(QPointF(0, dss::chatlayout::kShadowOffsetY), shadowLayer);
    painter->drawImage(QPointF(0, 0), layer);
    const double opacity = painter->opacity();
    for (const Icon &icon : std::as_const(icons)) {
        painter->setOpacity(opacity * icon.opacity);
        painter->drawImage(icon.rect, icon.image);
    }
    painter->restore();
    // Noch ungenaue Bilder in Ruhe: nächstes Bild spätestens nach einem Takt
    if (m_refinePending && (!m_timer.isActive() || m_timer.remainingTime() > kTickMs))
        m_timer.start(kTickMs);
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

    // Gauss-Kern, Radius 3 σ, Summe 1; ausserhalb des Bildes ist es durchsichtig
    const int radius = sigma > 0 ? std::max(1, int(std::ceil(3 * sigma))) : 0;

    // Alpha und Abschnitte mit Inhalt je Zeile (P16 N2, P17 N2): Ausserhalb der Abschnitte ist die
    // Maske 0, dort wird nicht gerechnet. Abschnitte mit einer Lücke bis 2 · Radius + 1 sind einer,
    // so überschneiden sich ihre Reichweiten nicht. Nullen tragen zu keiner Summe bei, das Ergebnis
    // bleibt bitgleich (Test tst_chatzeichner::shadowBlur gegen die Rechnung über alle Pixel). Ein
    // Rahmen (Grundschein der Farbfläche) hat in den mittleren Zeilen zwei schmale Abschnitte.
    struct Span
    {
        int first;
        int last;
    };
    std::vector<float> mask(size_t(w) * h);
    std::vector<Span> spans;
    std::vector<size_t> rowSpans(size_t(h) + 1, 0); // Abschnitte der Zeile y: rowSpans[y] … rowSpans[y + 1]
    for (int y = 0; y < h; ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        float *m = mask.data() + size_t(y) * w;
        rowSpans[size_t(y)] = spans.size();
        for (int x = 0; x < w; ++x) {
            const int a = qAlpha(line[x]);
            m[x] = float(a);
            if (!a)
                continue;
            if (spans.size() > rowSpans[size_t(y)] && x - spans.back().last <= 2 * radius + 1)
                spans.back().last = x;
            else
                spans.push_back({x, x});
        }
    }
    rowSpans[size_t(h)] = spans.size();
    if (spans.empty())
        return out; // nichts mit Deckkraft

    // Ergebnis einer Zeile (Werte vor der Deckkraft) in die Zeile des Bildes
    const auto write = [&](int y, const float *values, int first, int last) {
        auto *line = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = first; x <= last; ++x) {
            const int value = std::clamp(int(std::lround(values[x] * alpha)), 0, 255);
            line[x] = qRgba(0, 0, 0, value); // Schwarz, vormultipliziert
        }
    };
    if (radius == 0) {
        for (int y = 0; y < h; ++y)
            for (size_t s = rowSpans[size_t(y)]; s < rowSpans[size_t(y) + 1]; ++s)
                write(y, mask.data() + size_t(y) * w, spans[s].first, spans[s].last);
        return out;
    }

    std::vector<float> kernel(size_t(2 * radius + 1));
    float sum = 0;
    for (int i = -radius; i <= radius; ++i) {
        kernel[size_t(i + radius)] = float(std::exp(-(i * i) / (2 * sigma * sigma)));
        sum += kernel[size_t(i + radius)];
    }
    for (float &k : kernel)
        k /= sum;
    // Über Zeiger statt operator[]: im Debug-Bau sonst ein Aufruf je Schritt (P16 N2)
    std::vector<float> tmp(mask.size()); // 0 ausserhalb der gerechneten Stellen
    const float *k = kernel.data() + radius; // k[i] für i = −radius … radius
    // Waagrecht: je Abschnitt nur in seiner Reichweite
    for (int y = 0; y < h; ++y) {
        const float *in = mask.data() + size_t(y) * w;
        float *row = tmp.data() + size_t(y) * w;
        for (size_t s = rowSpans[size_t(y)]; s < rowSpans[size_t(y) + 1]; ++s) {
            const int last = std::min(w - 1, spans[s].last + radius);
            for (int x = std::max(0, spans[s].first - radius); x <= last; ++x) {
                float v = 0;
                const int hi = std::min(radius, w - 1 - x);
                for (int i = std::max(-radius, -x); i <= hi; ++i)
                    v += k[i] * in[x + i];
                row[x] = v;
            }
        }
    }
    // Senkrecht, Zeile für Zeile (fortlaufend im Speicher): in der Vereinigung der Reichweiten der
    // Zeilen y − Radius … y + Radius. Je Pixel dieselbe Reihenfolge der Summen wie vorher (i steigend).
    std::vector<float> acc(size_t(w), 0.0f);
    std::vector<Span> reach;
    for (int y = 0; y < h; ++y) {
        const int lo = std::max(-radius, -y);
        const int hi = std::min(radius, h - 1 - y);
        reach.clear();
        for (int i = lo; i <= hi; ++i) {
            for (size_t s = rowSpans[size_t(y + i)]; s < rowSpans[size_t(y + i) + 1]; ++s)
                reach.push_back({std::max(0, spans[s].first - radius), std::min(w - 1, spans[s].last + radius)});
        }
        if (reach.empty())
            continue;
        std::sort(reach.begin(), reach.end(), [](const Span &a, const Span &b) { return a.first < b.first; });
        size_t merged = 0;
        for (size_t r = 1; r < reach.size(); ++r) {
            if (reach[r].first <= reach[merged].last + 1)
                reach[merged].last = std::max(reach[merged].last, reach[r].last);
            else
                reach[++merged] = reach[r];
        }
        reach.resize(merged + 1);
        for (const Span &r : reach) {
            float *a = acc.data();
            std::fill(a + r.first, a + r.last + 1, 0.0f);
            for (int i = lo; i <= hi; ++i) {
                const float *in = tmp.data() + size_t(y + i) * w;
                const float ki = k[i];
                for (int x = r.first; x <= r.last; ++x)
                    a[x] += ki * in[x];
            }
            write(y, a, r.first, r.last);
        }
    }
    return out;
}

} // namespace dss
