#include "chatlayout.h"

#include <QTextBoundaryFinder>

#include <algorithm>

namespace dss {

bool ChatFont::load(const QByteArray &fontFile)
{
    metrics = {};
    return widths.load(fontFile) && fontLineMetrics(fontFile, &metrics);
}

namespace {

// Zeichen, die ohne eigene Glyphe nichts breiter machen (Kombinationszeichen, ZWJ, ZWSP,
// Variantenwähler U+FE0F)
bool invisible(char32_t c)
{
    switch (QChar::category(c)) {
    case QChar::Mark_NonSpacing:
    case QChar::Mark_Enclosing:
    case QChar::Other_Format:
        return true;
    default:
        return false;
    }
}

// Schriftzeichen (Grapheme) eines Textes, damit ein Wort nie mitten in einem Zeichen mit
// Kombinationszeichen oder einem Ersatzpaar geteilt wird
QStringList graphemes(const QString &text)
{
    QStringList parts;
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    qsizetype start = 0;
    while (finder.toNextBoundary() >= 0) {
        const qsizetype end = finder.position();
        if (end > start)
            parts.append(text.mid(start, end - start));
        start = end;
    }
    return parts;
}

// Breite eines Emotes in der Zeile: so hoch wie die Zeile, Breite nach Seitenverhältnis
double emoteWidth(const Emote &emote, double height)
{
    if (emote.width > 0 && emote.height > 0)
        return height * emote.width / emote.height;
    return height;
}

// Füllt Zeilen von links nach rechts (gieriger Umbruch). pen: rechter Rand bisher, ab dem Einzug.
class LineBuilder
{
public:
    LineBuilder(const FontWidths &font, int fontSize, double indent, double maxWidth,
                double lineHeight)
        : m_font(font), m_fontSize(fontSize), m_indent(indent), m_maxWidth(maxWidth),
          m_lineHeight(lineHeight)
    {
    }

    void addSpace(const QString &space)
    {
        if (m_line.runs.isEmpty())
            return; // Leerzeichen am Zeilenanfang fallen weg
        m_pendingText += space;
        m_pending += chatTextWidth(m_font, space, m_fontSize);
    }

    void addWord(const QString &word)
    {
        const double width = chatTextWidth(m_font, word, m_fontSize);
        if (!fits(width))
            newLine();
        if (m_line.runs.isEmpty() && width > m_maxWidth) {
            splitWord(word);
            return;
        }
        placeText(word, width);
    }

    void addEmote(const Emote &emote)
    {
        double height = m_lineHeight;
        double width = emoteWidth(emote, height);
        if (emote.zeroWidth && m_lastEmote >= 0) {
            const ChatLayoutRun &base = m_line.runs.at(m_lastEmote);
            ChatLayoutRun run;
            run.text = emote.name;
            run.emote = emote;
            run.width = width;
            run.height = height;
            run.x = base.x + (base.width - width) / 2;
            run.overlay = true;
            m_line.runs.append(run);
            m_pending = 0; // Leerzeichen vor dem Zero-Width-Emote zählen nicht
            m_pendingText.clear();
            return;
        }
        if (width > m_maxWidth && m_maxWidth > 0) {
            height *= m_maxWidth / width;
            width = m_maxWidth;
        }
        if (!fits(width))
            newLine();
        ChatLayoutRun run;
        run.text = emote.name;
        run.emote = emote;
        run.x = m_indent + m_pen + m_pending;
        run.width = width;
        run.height = height;
        m_pen += m_pending + width;
        m_pending = 0;
        m_pendingText.clear();
        m_textOpen = false;
        m_lastEmote = int(m_line.runs.size());
        m_line.runs.append(run);
    }

    QList<ChatLayoutLine> finish()
    {
        newLine();
        return m_lines;
    }

private:
    bool fits(double width) const
    {
        return m_line.runs.isEmpty() || m_pen + m_pending + width <= m_maxWidth;
    }

    void placeText(const QString &text, double width)
    {
        if (m_textOpen) {
            ChatLayoutRun &run = m_line.runs.last();
            run.text += m_pendingText + text;
            run.width += m_pending + width;
        } else {
            ChatLayoutRun run;
            run.text = text;
            run.x = m_indent + m_pen + m_pending;
            run.width = width;
            m_line.runs.append(run);
            m_textOpen = true;
        }
        m_pen += m_pending + width;
        m_pending = 0;
        m_pendingText.clear();
    }

    // Wort breiter als die ganze Zeile: an Graphemgrenzen teilen, jedes Stück so lang wie möglich
    void splitWord(const QString &word)
    {
        QString piece;
        double pieceWidth = 0;
        for (const QString &g : graphemes(word)) {
            const double w = chatTextWidth(m_font, g, m_fontSize);
            if (!piece.isEmpty() && pieceWidth + w > m_maxWidth) {
                placeText(piece, pieceWidth);
                newLine();
                piece.clear();
                pieceWidth = 0;
            }
            piece += g;
            pieceWidth += w;
        }
        if (!piece.isEmpty())
            placeText(piece, pieceWidth);
    }

    void newLine()
    {
        if (!m_line.runs.isEmpty()) {
            m_line.width = m_pen;
            m_lines.append(m_line);
        }
        m_line = {};
        m_pen = 0;
        m_pending = 0;
        m_pendingText.clear();
        m_textOpen = false;
        m_lastEmote = -1;
    }

    const FontWidths &m_font;
    const int m_fontSize;
    const double m_indent;
    const double m_maxWidth;
    const double m_lineHeight;
    QList<ChatLayoutLine> m_lines;
    ChatLayoutLine m_line;
    double m_pen = 0;
    double m_pending = 0;     // Leerzeichen seit dem letzten Stück, erst beim nächsten Stück gesetzt
    QString m_pendingText;
    bool m_textOpen = false;  // letztes Stück der Zeile ist Text, ein Wort hängt sich dort an
    int m_lastEmote = -1;     // letztes Emote der Zeile, Grundlage für Zero-Width-Emotes
};

// Name, der höchstens maxWidth breit ist; sonst gekürzt mit «…»
QString elidedName(const FontWidths &font, const QString &name, int fontSize, double maxWidth,
                   double *width)
{
    *width = chatTextWidth(font, name, fontSize);
    if (*width <= maxWidth)
        return name;
    const QString ellipsis(QChar(chatlayout::kEllipsis));
    const double ellipsisWidth = chatTextWidth(font, ellipsis, fontSize);
    QString result;
    double used = 0;
    for (const QString &g : graphemes(name)) {
        const double w = chatTextWidth(font, g, fontSize);
        if (used + w + ellipsisWidth > maxWidth)
            break;
        result += g;
        used += w;
    }
    if (used + ellipsisWidth > maxWidth) {
        *width = 0;
        return {};
    }
    *width = used + ellipsisWidth;
    return result + ellipsis;
}

} // namespace

double chatTextWidth(const FontWidths &font, QStringView text, int pixelSize)
{
    double width = 0;
    for (const char32_t c : text.toUcs4()) {
        const int units = font.isValid() ? font.advanceUnits(c) : -1;
        if (units >= 0)
            width += double(units) * pixelSize / font.unitsPerEm();
        else if (!invisible(c))
            width += chatlayout::kMissingGlyphEm * pixelSize;
    }
    return width;
}

double chatBaseline(const FontLineMetrics &metrics, int pixelSize, double lineHeight)
{
    if (metrics.unitsPerEm <= 0)
        return lineHeight * 0.8;
    const double ascent = fontMetricPixels(metrics.ascent, pixelSize, metrics.unitsPerEm);
    const double descent = fontMetricPixels(metrics.descent, pixelSize, metrics.unitsPerEm);
    return (lineHeight - (ascent + descent)) / 2 + ascent;
}

ChatMessageLayout layoutChatMessage(const ChatFeedMessage &message, const EmoteIndex &index,
                                    const ChatFont &textFont, const ChatFont &nameFont,
                                    const ChatLayoutParams &params, bool iconShown,
                                    const ChatImageSize &gifSize, const ChatEmoteReady &emoteReady)
{
    ChatMessageLayout layout;
    const double lineHeight = params.lineHeight();
    layout.lineHeight = lineHeight;
    layout.icon = iconShown && params.platformIcon;
    layout.iconSize = layout.icon ? lineHeight : 0;
    layout.nameX = layout.icon ? lineHeight + params.fontSize * chatlayout::kIconGapFactor : 0;
    layout.indent = layout.nameX;
    layout.nameBaseline = chatBaseline(nameFont.metrics, params.fontSize, lineHeight);
    layout.textBaseline = chatBaseline(textFont.metrics, params.fontSize, lineHeight);
    const double maxWidth = std::max(0.0, params.reserve * (params.boxWidth - layout.indent));
    layout.name = elidedName(nameFont.widths, message.userName, params.fontSize, maxWidth,
                             &layout.nameWidth);

    // Text: Abschnitte in Wörter, Leerzeichen und Emotes
    QList<ChatSegment> segments = chatSegments(message.fragments, index);
    if (message.fragments.isEmpty() && !message.text.isEmpty())
        segments.append(ChatSegment{message.text, std::nullopt});
    LineBuilder builder(textFont.widths, params.fontSize, layout.indent, maxWidth, lineHeight);
    for (const ChatSegment &segment : segments) {
        if (segment.emote && (!emoteReady || emoteReady(*segment.emote))) {
            builder.addEmote(*segment.emote);
            continue;
        }
        // Text, auch ein Emote ohne Bild (sein Wort, ohne Leerzeichen)
        QString word;
        for (const QChar c : segment.text) {
            if (c == u' ') {
                if (!word.isEmpty())
                    builder.addWord(word);
                word.clear();
                builder.addSpace(QStringLiteral(" "));
            } else {
                word += c;
            }
        }
        if (!word.isEmpty())
            builder.addWord(word);
    }
    layout.lines = builder.finish();
    double y = lineHeight; // unter der Kopfzeile
    for (ChatLayoutLine &line : layout.lines) {
        line.y = y;
        y += lineHeight;
    }

    // GIFs: je eines in einer eigenen Zeile, oben bündig, höchstens kGifLines Zeilen hoch; ein GIF,
    // das nicht geladen ist, bekommt keine Zeile (P16 N1)
    const double gifRow = chatlayout::kGifLines * lineHeight;
    for (const ChatGif &gif : chatGifs(message.fragments)) {
        ChatLayoutGif item;
        item.gif = gif;
        item.x = layout.indent;
        item.y = y;
        const QSize size = gifSize ? gifSize(gif.url) : QSize();
        if (gifSize && size.isEmpty())
            continue;
        if (size.width() > 0 && size.height() > 0) {
            item.height = gifRow;
            item.width = gifRow * size.width() / size.height();
            if (item.width > maxWidth) {
                item.width = maxWidth;
                item.height = maxWidth * size.height() / size.width();
            }
        } else {
            item.width = item.height = std::min(gifRow, maxWidth);
        }
        layout.gifs.append(item);
        y += gifRow;
    }
    layout.height = y;
    return layout;
}

ChatBoxLayout chatBoxLayout(const QList<double> &heights, const ChatLayoutParams &params)
{
    // Kleine Toleranz gegen Rundung beim Abziehen der Höhen
    constexpr double kEpsilon = 1e-6;
    ChatBoxLayout box;
    box.first = int(heights.size());
    if (params.newestAt == ChatNewestAt::Top) {
        // Neueste oben bündig, ältere darunter; was unten nicht ganz passt, fällt weg
        double top = 0;
        for (qsizetype i = heights.size() - 1; i >= 0; --i) {
            if (params.maxMessages > 0 && box.tops.size() >= params.maxMessages)
                break;
            if (top + heights.at(i) > params.boxHeight + kEpsilon)
                break;
            box.tops.prepend(top);
            box.first = int(i);
            top += heights.at(i) + params.gap();
        }
        return box;
    }
    double bottom = params.boxHeight;
    for (qsizetype i = heights.size() - 1; i >= 0; --i) {
        if (params.maxMessages > 0 && box.tops.size() >= params.maxMessages)
            break;
        const double top = bottom - heights.at(i);
        if (top < -kEpsilon)
            break;
        box.tops.prepend(std::max(0.0, top));
        box.first = int(i);
        bottom = top - params.gap();
    }
    return box;
}

QRectF chatIconRect(double iconSize, const QSizeF &fileSize, bool youtube)
{
    if (iconSize <= 0 || fileSize.width() <= 0 || fileSize.height() <= 0)
        return {};
    const double side = iconSize * (youtube ? chatlayout::kYouTubeBoxFactor : 1.0);
    const double scale = std::min(side / fileSize.width(), side / fileSize.height());
    const double w = fileSize.width() * scale;
    const double h = fileSize.height() * scale;
    return {(iconSize - w) / 2, (iconSize - h) / 2, w, h};
}

double chatRiseOffset(qint64 newestAgeMs, double newestHeight, int fontSize, ChatNewestAt newestAt)
{
    const double sign = newestAt == ChatNewestAt::Top ? -1 : 1; // P17 C2: bei top gespiegelt
    return sign * (1 - chatRiseProgress(0, newestAgeMs)) * (newestHeight + fontSize * chatlayout::kMessageGapFactor);
}

} // namespace dss
