// P16 A4: Zeilenumbruch der Chat-Quelle im Kern (Plan 4.4) ohne Qt Gui: Breiten aus cmap/hmtx,
// Umbruch an Leerzeichen, lange Wörter, Emotes (unteilbar, Zero-Width, breit), GIF-Zeile, Name,
// Höhe je Nachricht, was in den Kasten passt. Dazu die Messung der Abweichung zu Qt: Qt Gui nur im
// Test (QRawFont, QFontMetricsF wie der Zeichner des Editors, Plattform offscreen).
// Schrift: Be Vietnam Pro aus src/common/schriften/; Nachrichten aus den Testnachrichten von
// EventSub (tests/daten/twitch/).

#include "chatlayout.h"
#include "eventsubprotocol.h"

#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QRawFont>
#include <QTest>

using namespace dss;
using events::Event;

namespace {

QByteArray fontData(const char *name)
{
    QFile file(QStringLiteral(DSS_TEST_BUILTIN_FONT_DIR "/") + QLatin1String(name));
    if (!file.open(QIODevice::ReadOnly))
        qFatal("Schrift %s fehlt", name);
    return file.readAll();
}

ChatFont chatFont(const char *name)
{
    ChatFont font;
    if (!font.load(fontData(name)))
        qFatal("Schrift %s nicht lesbar", name);
    return font;
}

Event twitchEvent(const QString &name)
{
    QFile file(QStringLiteral(DSS_TEST_TWITCH_DIR "/") + name);
    if (!file.open(QIODevice::ReadOnly))
        qFatal("Testdatei %s fehlt", qPrintable(name));
    twitch::Message message;
    QString error;
    if (!twitch::parseMessage(file.readAll(), &message, &error))
        qFatal("%s nicht lesbar: %s", qPrintable(name), qPrintable(error));
    const std::optional<Event> e =
        twitch::toEvent(message, {QStringLiteral("100000001"), QStringLiteral("100000002")}, &error);
    if (!e)
        qFatal("%s: %s", qPrintable(name), qPrintable(error));
    return *e;
}

// Nachricht, wie sie der Feed aus der Testdatei macht
ChatFeedMessage feedMessage(const QString &name)
{
    ChatFeed feed;
    if (!feed.add(twitchEvent(name), 0))
        qFatal("%s ergibt keine Nachricht", qPrintable(name));
    return feed.messages().last();
}

ChatFeedMessage textMessage(const QString &text, const QString &userName = QStringLiteral("Zuschauer42"))
{
    ChatFeedMessage m;
    m.platform = ChatPlatform::Twitch;
    m.userName = userName;
    m.text = text;
    m.fragments = {ChatFragment{QStringLiteral("text"), text, {}, {}, {}, {}}};
    return m;
}

ChatLayoutParams params(int boxWidth, int fontSize = 26, int boxHeight = 640)
{
    ChatLayoutParams p;
    p.boxWidth = boxWidth;
    p.boxHeight = boxHeight;
    p.fontSize = fontSize;
    return p;
}

double maxLineWidth(const ChatMessageLayout &l, const ChatLayoutParams &p)
{
    return p.reserve * (p.boxWidth - l.indent);
}

// Text aller Zeilen ohne Emotes, Zeilen mit Leerzeichen verbunden
QString joinedText(const ChatMessageLayout &l)
{
    QStringList parts;
    for (const ChatLayoutLine &line : l.lines)
        for (const ChatLayoutRun &run : line.runs)
            if (!run.emote)
                parts.append(run.text);
    return parts.join(u' ');
}

// Texte für die Messung: Umlaute, lange Wörter, Satzzeichen, Ziffern, Gross und Klein
const QStringList &measureTexts()
{
    static const QStringList texts = {
        QStringLiteral("Hallo zusammen, wie geht es euch heute?"),
        QStringLiteral("Grüsse aus Zürich! Äpfel, Öl und Übermut – fünf Bücher für Jörg."),
        QStringLiteral("Donaudampfschifffahrtsgesellschaftskapitänsmütze"),
        QStringLiteral("WWWWWWWWWWWWWWWWWWWW MMMMMMMMMMMMMMMMMM"),
        QStringLiteral("iiiiiiiiiiiiiiiiiiiiiiiiiiiii lllllllllllllllllll ............"),
        QStringLiteral("AVATAR Tower LTA Yo Wa Te ToTo VAVA \"Anführung\" «Guillemets» (Klammern)"),
        QStringLiteral("0123456789 + 42 % = 3,14 € / 7 $ @Zuschauer #Hashtag"),
        QStringLiteral("Ich glaube, das war der beste Stream der Woche, danke für alles und bis morgen!"),
        QStringLiteral("ÄÖÜäöüéèàçñ ÀÉÎÕÛ ÿ"),
    };
    return texts;
}

} // namespace

class TestChatUmbruch : public QObject
{
    Q_OBJECT

private slots:
    void fontWidths_matchQRawFont_data();
    void fontWidths_matchQRawFont();
    void fontWidths_invalid();
    void textWidth_missingAndInvisible();
    void wrap_words();
    void wrap_longWord();
    void wrap_spacesDropped();
    void emote_fromEventSub();
    void emote_unsplittableNextLine();
    void emote_zeroWidthAndWide();
    void gif_ownLine();
    void emote_missingImageAsWord();
    void name_iconAndElide();
    void height_perMessage();
    void boxLayout();
    void boxLayoutTop();
    void paramsEquality();
    void qtDeviation();
    void qtLinesInsideBox();

private:
    EmoteIndex m_index;
};

void TestChatUmbruch::fontWidths_matchQRawFont_data()
{
    QTest::addColumn<QString>("file");
    QTest::newRow("Regular") << QStringLiteral("BeVietnamPro-Regular.ttf");
    QTest::newRow("SemiBold") << QStringLiteral("BeVietnamPro-SemiBold.ttf");
}

// Jedes Zeichen der Schrift: Glyphe und Vorschub wie Qt sie aus derselben Datei liest (QRawFont
// in Einheiten der Schrift: Pixelgrösse = unitsPerEm, Entwurfsmasse)
void TestChatUmbruch::fontWidths_matchQRawFont()
{
    QFETCH(QString, file);
    const QByteArray data = fontData(qPrintable(file));
    FontWidths widths;
    QVERIFY(widths.load(data));
    QCOMPARE(widths.unitsPerEm(), 1000);
    // Be Vietnam Pro (beide Dateien): 459 Zeichen mit Glyphe (gemessen 2026-12-01)
    QCOMPARE(widths.characterCount(), 459);
    for (const char32_t c : {U'a', U'ä', U'ö', U'ü', U'Ä', U'é', U'€', U'«', U'…', U' '})
        QVERIFY2(widths.advanceUnits(c) > 0, qPrintable(QString::number(uint(c), 16)));
    QCOMPARE(widths.advanceUnits(U'\U0001F600'), -1); // Emoji: nicht in der Schrift

    const QRawFont raw(data, widths.unitsPerEm(), QFont::PreferNoHinting);
    QVERIFY(raw.isValid());
    int compared = 0;
    for (const char32_t c : widths.characters()) {
        const QString s = QString::fromUcs4(&c, 1);
        QVERIFY2(raw.supportsCharacter(c), qPrintable(QString::number(uint(c), 16)));
        const QList<quint32> glyphs = raw.glyphIndexesForString(s);
        QCOMPARE(glyphs.size(), 1);
        const QList<QPointF> advances = raw.advancesForGlyphIndexes(
            glyphs, QRawFont::SeparateAdvances | QRawFont::UseDesignMetrics);
        QVERIFY2(qAbs(advances.first().x() - widths.advanceUnits(c)) < 0.01,
                 qPrintable(QStringLiteral("U+%1: Qt %2, Kern %3")
                                .arg(uint(c), 4, 16, QLatin1Char('0'))
                                .arg(advances.first().x())
                                .arg(widths.advanceUnits(c))));
        ++compared;
    }
    qInfo("%s: %d Zeichen verglichen", qPrintable(file), compared);
}

void TestChatUmbruch::fontWidths_invalid()
{
    FontWidths widths;
    QVERIFY(!widths.load(QByteArray("keine Schrift")));
    QVERIFY(!widths.isValid());
    ChatFont font;
    QVERIFY(!font.load(QByteArray(64, '\0')));
    QVERIFY(!font.isValid());
    // Ohne Schrift: jedes sichtbare Zeichen zählt als Schätzung 1,2 em
    QCOMPARE(chatTextWidth(widths, u"ab", 10), 24.0);
}

void TestChatUmbruch::textWidth_missingAndInvisible()
{
    const ChatFont font = chatFont("BeVietnamPro-Regular.ttf");
    const int a = font.widths.advanceUnits(U'a');
    QCOMPARE(chatTextWidth(font.widths, u"a", 26), a * 26 / 1000.0);
    QCOMPARE(chatTextWidth(font.widths, u"aa", 40), 2 * a * 40 / 1000.0);
    // Emoji: 1,2 em; mit Variantenwähler U+FE0F und ZWJ nicht breiter
    QCOMPARE(chatTextWidth(font.widths, u"\U0001F600", 20), 24.0);
    QCOMPARE(chatTextWidth(font.widths, u"❤️", 20), 24.0);
    QCOMPARE(chatTextWidth(font.widths, u"\U0001F468‍\U0001F469", 20), 48.0);
    QCOMPARE(chatTextWidth(font.widths, u"", 20), 0.0);
}

void TestChatUmbruch::wrap_words()
{
    const ChatFont text = chatFont("BeVietnamPro-Regular.ttf");
    const ChatFont name = chatFont("BeVietnamPro-SemiBold.ttf");
    const ChatFeedMessage m = textMessage(measureTexts().at(7));
    for (const int boxWidth : {160, 260, 520, 1200}) {
        const ChatLayoutParams p = params(boxWidth);
        const ChatMessageLayout l = layoutChatMessage(m, m_index, text, name, p, true);
        const double max = maxLineWidth(l, p);
        QVERIFY(!l.lines.isEmpty());
        for (int i = 0; i < l.lines.size(); ++i) {
            const ChatLayoutLine &line = l.lines.at(i);
            QCOMPARE(line.runs.size(), 1);
            const ChatLayoutRun &run = line.runs.first();
            QCOMPARE(run.x, l.indent);
            QVERIFY2(line.width <= max, qPrintable(QString::number(line.width)));
            QCOMPARE(run.width, chatTextWidth(text.widths, run.text, p.fontSize));
            QVERIFY(!run.text.startsWith(u' ') && !run.text.endsWith(u' '));
            // gierig: das erste Wort der nächsten Zeile hätte nicht mehr gepasst
            if (i + 1 < l.lines.size()) {
                const QString next = l.lines.at(i + 1).runs.first().text.section(u' ', 0, 0);
                QVERIFY(line.width + chatTextWidth(text.widths, QStringLiteral(" ") + next, p.fontSize) > max);
            }
        }
        QCOMPARE(joinedText(l), m.text);
        if (boxWidth == 1200)
            QCOMPARE(l.lines.size(), 1);
        else
            QVERIFY(l.lines.size() > 1);
    }
}

void TestChatUmbruch::wrap_longWord()
{
    const ChatFont text = chatFont("BeVietnamPro-Regular.ttf");
    const QString word = measureTexts().at(2);
    const ChatFeedMessage m = textMessage(QStringLiteral("Ein ") + word + QStringLiteral(" Ende"));
    const ChatLayoutParams p = params(220);
    const ChatMessageLayout l = layoutChatMessage(m, m_index, text, text, p, false);
    const double max = maxLineWidth(l, p);
    QCOMPARE(l.indent, 0.0);
    QVERIFY(l.lines.size() >= 4);
    // «Ein» allein, dann das Wort in Stücken ab einer neuen Zeile, jedes so lang wie möglich
    QCOMPARE(l.lines.first().runs.first().text, QStringLiteral("Ein"));
    QString joined;
    for (int i = 1; i < l.lines.size(); ++i) {
        const ChatLayoutLine &line = l.lines.at(i);
        QVERIFY(line.width <= max);
        joined += line.runs.first().text;
    }
    QVERIFY2(joined.startsWith(word), qPrintable(joined));
    for (int i = 1; i + 2 < l.lines.size(); ++i) {
        const QString nextChar = l.lines.at(i + 1).runs.first().text.left(1);
        QVERIFY(l.lines.at(i).width + chatTextWidth(text.widths, nextChar, p.fontSize) > max);
    }
    // Umlaut mit Kombinationszeichen (a + U+0308) bleibt beim Teilen ganz
    const QString combined = QString(40, u'a').replace(20, 1, QStringLiteral("ä"));
    const ChatMessageLayout c =
        layoutChatMessage(textMessage(combined), m_index, text, text, params(120), false);
    for (const ChatLayoutLine &line : c.lines)
        QVERIFY(!line.runs.first().text.startsWith(QChar(0x0308)));
}

void TestChatUmbruch::wrap_spacesDropped()
{
    const ChatFont text = chatFont("BeVietnamPro-Regular.ttf");
    const ChatMessageLayout l = layoutChatMessage(textMessage(QStringLiteral("   Hallo   Welt   ")),
                                                  m_index, text, text, params(520), false);
    QCOMPARE(l.lines.size(), 1);
    QCOMPARE(l.lines.first().runs.first().text, QStringLiteral("Hallo   Welt"));
    QCOMPARE(l.lines.first().runs.first().x, 0.0);
    // Nur Leerzeichen oder leer: keine Textzeile
    QVERIFY(layoutChatMessage(textMessage(QStringLiteral("    ")), m_index, text, text, params(520),
                              false).lines.isEmpty());
    QVERIFY(layoutChatMessage(textMessage(QString()), m_index, text, text, params(520), false)
                .lines.isEmpty());
}

void TestChatUmbruch::emote_fromEventSub()
{
    const ChatFont text = chatFont("BeVietnamPro-Regular.ttf");
    const ChatFeedMessage m = feedMessage(QStringLiteral("chat_emote_animiert.json"));
    const ChatLayoutParams p = params(520);
    const ChatMessageLayout l = layoutChatMessage(m, m_index, text, text, p, true);
    QCOMPARE(l.lines.size(), 1);
    const QList<ChatLayoutRun> &runs = l.lines.first().runs;
    QCOMPARE(runs.size(), 2);
    QCOMPARE(runs.at(0).text, QStringLiteral("Hallo"));
    QVERIFY(runs.at(1).emote);
    QCOMPARE(runs.at(1).emote->provider, EmoteProvider::Twitch);
    QVERIFY(runs.at(1).emote->animated);
    QCOMPARE(runs.at(1).text, QStringLiteral("testka1Tanz"));
    // Twitch-Emote ohne Grösse: quadratisch, so hoch wie die Zeile, nach «Hallo» und einem Leerzeichen
    QCOMPARE(runs.at(1).height, p.lineHeight());
    QCOMPARE(runs.at(1).width, p.lineHeight());
    QCOMPARE(runs.at(1).x, l.indent + chatTextWidth(text.widths, u"Hallo ", p.fontSize));
    QCOMPARE(l.lines.first().width, runs.at(1).x + runs.at(1).width - l.indent);
}

void TestChatUmbruch::emote_unsplittableNextLine()
{
    const ChatFont text = chatFont("BeVietnamPro-Regular.ttf");
    const ChatFeedMessage m = feedMessage(QStringLiteral("chat_emote_animiert.json"));
    // Kasten, in den «Hallo» passt, «Hallo» + Emote aber nicht
    const double hallo = chatTextWidth(text.widths, u"Hallo ", 26);
    ChatLayoutParams p = params(int((hallo + 26 * 1.45 / 2) / chatlayout::kWrapReserve));
    const ChatMessageLayout l = layoutChatMessage(m, m_index, text, text, p, false);
    QCOMPARE(l.lines.size(), 2);
    QCOMPARE(l.lines.at(0).runs.first().text, QStringLiteral("Hallo"));
    QVERIFY(l.lines.at(1).runs.first().emote);
    QCOMPARE(l.lines.at(1).runs.first().x, 0.0);
    QCOMPARE(l.lines.at(1).y, 2 * p.lineHeight());
}

void TestChatUmbruch::emote_zeroWidthAndWide()
{
    const ChatFont text = chatFont("BeVietnamPro-Regular.ttf");
    EmoteIndex index;
    Emote base{EmoteProvider::Bttv, QStringLiteral("b1"), QStringLiteral("Basis"), false, false, 28, 28};
    Emote hat{EmoteProvider::SevenTv, QStringLiteral("h1"), QStringLiteral("Hut"), false, true, 14, 28};
    Emote wide{EmoteProvider::Bttv, QStringLiteral("w1"), QStringLiteral("Breit"), false, false, 112, 28};
    index.setList(EmoteProvider::Bttv, false, {base, wide});
    index.setList(EmoteProvider::SevenTv, false, {hat});
    const ChatLayoutParams p = params(520);
    const double lh = p.lineHeight();

    const ChatMessageLayout l = layoutChatMessage(textMessage(QStringLiteral("Basis Hut Text")),
                                                  index, text, text, p, false);
    QCOMPARE(l.lines.size(), 1);
    const QList<ChatLayoutRun> &runs = l.lines.first().runs;
    QCOMPARE(runs.size(), 3);
    QCOMPARE(runs.at(0).emote->name, QStringLiteral("Basis"));
    QCOMPARE(runs.at(0).width, lh);
    QVERIFY(runs.at(1).overlay);
    QCOMPARE(runs.at(1).width, lh / 2);
    QCOMPARE(runs.at(1).x, runs.at(0).x + lh / 4); // mittig über der Basis
    // Das Leerzeichen vor dem Hut zählt nicht, das danach schon
    QCOMPARE(runs.at(2).text, QStringLiteral("Text"));
    QCOMPARE(runs.at(2).x, lh + chatTextWidth(text.widths, u" ", p.fontSize));

    // Breites Emote: Breite nach Seitenverhältnis; breiter als die Zeile → verkleinert
    const ChatMessageLayout w =
        layoutChatMessage(textMessage(QStringLiteral("Breit")), index, text, text, p, false);
    QCOMPARE(w.lines.first().runs.first().width, 4 * lh);
    const ChatLayoutParams narrow = params(100);
    const ChatMessageLayout n =
        layoutChatMessage(textMessage(QStringLiteral("Breit")), index, text, text, narrow, false);
    const ChatLayoutRun &small = n.lines.first().runs.first();
    QCOMPARE(small.width, maxLineWidth(n, narrow));
    QCOMPARE(small.height, small.width / 4);
}

void TestChatUmbruch::gif_ownLine()
{
    const ChatFont text = chatFont("BeVietnamPro-Regular.ttf");
    const ChatFeedMessage m = feedMessage(QStringLiteral("chat_gif.json"));
    const QList<ChatGif> gifs = chatGifs(m.fragments);
    QCOMPARE(gifs.size(), 1);
    const ChatLayoutParams p = params(520);
    const double row = chatlayout::kGifLines * p.lineHeight();

    // Grösse unbekannt: quadratisch, so hoch wie die GIF-Zeile, unter den Textzeilen
    const ChatMessageLayout l = layoutChatMessage(m, m_index, text, text, p, true);
    QCOMPARE(l.gifs.size(), 1);
    QCOMPARE(l.gifs.first().gif, gifs.first());
    QCOMPARE(l.gifs.first().x, l.indent);
    QCOMPARE(l.gifs.first().y, p.lineHeight() * (1 + l.lines.size()));
    QCOMPARE(l.gifs.first().height, row);
    QCOMPARE(l.gifs.first().width, row);
    QCOMPARE(l.height, l.gifs.first().y + row);

    // Bekannte Grösse 2:1; zu breit für den Kasten → auf die Zeilenbreite verkleinert
    const ChatImageSize size = [](const QString &) { return QSize(200, 100); };
    const ChatMessageLayout wide = layoutChatMessage(m, m_index, text, text, p, false, size);
    QCOMPARE(wide.gifs.first().width, 2 * row);
    const ChatLayoutParams narrow = params(200);
    const ChatMessageLayout n = layoutChatMessage(m, m_index, text, text, narrow, false, size);
    QCOMPARE(n.gifs.first().width, maxLineWidth(n, narrow));
    QCOMPARE(n.gifs.first().height, n.gifs.first().width / 2);
    QCOMPARE(n.height, n.gifs.first().y + row); // Zeile bleibt gleich hoch

    // P16 N1: GIF nicht (noch nicht) geladen: keine Zeile, keine Lücke
    const ChatImageSize missing = [](const QString &) { return QSize(); };
    const ChatMessageLayout none = layoutChatMessage(m, m_index, text, text, p, true, missing);
    QVERIFY(none.gifs.isEmpty());
    QCOMPARE(none.height, p.lineHeight() * (1 + none.lines.size()));
}

void TestChatUmbruch::emote_missingImageAsWord()
{
    // P16 N1: Emote ohne Bild steht als sein Wort im Text, ohne Lücke
    const ChatFont text = chatFont("BeVietnamPro-Regular.ttf");
    EmoteIndex index;
    Emote base{EmoteProvider::Bttv, QStringLiteral("b1"), QStringLiteral("Basis"), false, false, 28, 28};
    Emote other{EmoteProvider::Bttv, QStringLiteral("b2"), QStringLiteral("Anders"), false, false, 28, 28};
    index.setList(EmoteProvider::Bttv, false, {base, other});
    const ChatLayoutParams p = params(520);
    const ChatEmoteReady onlyBase = [](const Emote &e) { return e.name == QLatin1String("Basis"); };
    const ChatMessageLayout l = layoutChatMessage(textMessage(QStringLiteral("Anders Basis und Anders")), index,
                                                  text, text, p, false, {}, onlyBase);
    QCOMPARE(l.lines.size(), 1);
    const QList<ChatLayoutRun> &runs = l.lines.first().runs;
    QCOMPARE(runs.size(), 3);
    QVERIFY(!runs.at(0).emote);
    QCOMPARE(runs.at(0).text, QStringLiteral("Anders"));
    QCOMPARE(runs.at(0).width, chatTextWidth(text.widths, u"Anders", p.fontSize));
    QVERIFY(runs.at(1).emote);
    QCOMPARE(runs.at(1).x, chatTextWidth(text.widths, u"Anders ", p.fontSize));
    QVERIFY(!runs.at(2).emote);
    QCOMPARE(runs.at(2).text, QStringLiteral("und Anders"));
    QCOMPARE(runs.at(2).x, runs.at(1).x + runs.at(1).width + chatTextWidth(text.widths, u" ", p.fontSize));

    // Ohne Funktion: alle als Bild
    const ChatMessageLayout all =
        layoutChatMessage(textMessage(QStringLiteral("Anders Basis")), index, text, text, p, false);
    QVERIFY(all.lines.first().runs.at(0).emote);
}

void TestChatUmbruch::name_iconAndElide()
{
    const ChatFont text = chatFont("BeVietnamPro-Regular.ttf");
    const ChatFont name = chatFont("BeVietnamPro-SemiBold.ttf");
    ChatLayoutParams p = params(520);
    const ChatFeedMessage m = textMessage(QStringLiteral("Hi"), QStringLiteral("Zuschauer42"));

    const ChatMessageLayout withIcon = layoutChatMessage(m, m_index, text, name, p, true);
    QVERIFY(withIcon.icon);
    QCOMPARE(withIcon.iconSize, p.lineHeight());
    QCOMPARE(withIcon.nameX, p.lineHeight() + 26 * chatlayout::kIconGapFactor);
    QCOMPARE(withIcon.indent, withIcon.nameX);
    QCOMPARE(withIcon.name, QStringLiteral("Zuschauer42"));
    QCOMPARE(withIcon.nameWidth, chatTextWidth(name.widths, u"Zuschauer42", 26));
    // Name im SemiBold breiter als im Regular
    QVERIFY(withIcon.nameWidth > chatTextWidth(text.widths, u"Zuschauer42", 26));

    // Ohne Datei oder abgeschaltet: kein Symbol, Name rückt nach links
    QCOMPARE(layoutChatMessage(m, m_index, text, name, p, false).nameX, 0.0);
    p.platformIcon = false;
    const ChatMessageLayout off = layoutChatMessage(m, m_index, text, name, p, true);
    QVERIFY(!off.icon);
    QCOMPARE(off.nameX, 0.0);
    QCOMPARE(off.lines.first().runs.first().x, 0.0);

    // Zu langer Name: mit «…» gekürzt, nicht breiter als die Zeile
    const ChatFeedMessage longName =
        textMessage(QStringLiteral("Hi"), QStringLiteral("SehrLangerZuschauernameMitÜbergrösse"));
    const ChatLayoutParams small = params(200);
    const ChatMessageLayout e = layoutChatMessage(longName, m_index, text, name, small, true);
    QVERIFY2(e.name.endsWith(QChar(chatlayout::kEllipsis)), qPrintable(e.name));
    QVERIFY(e.name.size() > 2);
    QVERIFY(e.nameWidth <= maxLineWidth(e, small));
    QCOMPARE(e.nameWidth, chatTextWidth(name.widths, e.name, 26));

    // Grundlinie: Text mittig in der Zeile
    QVERIFY(withIcon.textBaseline > 0 && withIcon.textBaseline < p.lineHeight());
    const double ascent = fontMetricPixels(text.metrics.ascent, 26, text.metrics.unitsPerEm);
    const double descent = fontMetricPixels(text.metrics.descent, 26, text.metrics.unitsPerEm);
    QCOMPARE(withIcon.textBaseline, (p.lineHeight() - ascent - descent) / 2 + ascent);
}

void TestChatUmbruch::height_perMessage()
{
    const ChatFont text = chatFont("BeVietnamPro-Regular.ttf");
    for (const int boxWidth : {160, 520}) {
        const ChatLayoutParams p = params(boxWidth);
        const ChatMessageLayout l =
            layoutChatMessage(textMessage(measureTexts().at(7)), m_index, text, text, p, true);
        QCOMPARE(l.height, p.lineHeight() * (1 + l.lines.size()));
        for (int i = 0; i < l.lines.size(); ++i)
            QCOMPARE(l.lines.at(i).y, p.lineHeight() * (1 + i));
    }
    // Nur Kopf
    const ChatLayoutParams p = params(520);
    QCOMPARE(layoutChatMessage(textMessage(QString()), m_index, text, text, p, true).height,
             p.lineHeight());
}

void TestChatUmbruch::boxLayout()
{
    ChatLayoutParams p = params(520, 20, 250); // Abstand 15
    QCOMPARE(p.gap(), 15.0);
    // Neueste unten bündig, dann mit Abstand darüber; die älteste passt nicht ganz
    ChatBoxLayout box = chatBoxLayout({100, 100, 100}, p);
    QCOMPARE(box.first, 1);
    QCOMPARE(box.tops, (QList<double>{35, 150}));
    // Passt genau
    p.boxHeight = 215;
    box = chatBoxLayout({100, 100}, p);
    QCOMPARE(box.first, 0);
    QCOMPARE(box.tops, (QList<double>{0, 115}));
    // Höchstzahl
    p.boxHeight = 1000;
    p.maxMessages = 2;
    box = chatBoxLayout({10, 20, 30, 40}, p);
    QCOMPARE(box.first, 2);
    QCOMPARE(box.count(), 2);
    // Neueste höher als der Kasten: keine
    p.maxMessages = 0;
    p.boxHeight = 50;
    box = chatBoxLayout({10, 60}, p);
    QCOMPARE(box.count(), 0);
    QCOMPARE(box.first, 2);
    QCOMPARE(chatBoxLayout({}, p).count(), 0);
}

// P17 C1 (Plan 4.): neueste oben bündig, ältere darunter; was unten nicht ganz passt, fällt weg
void TestChatUmbruch::boxLayoutTop()
{
    ChatLayoutParams p = params(520, 20, 250); // Abstand 15
    p.newestAt = ChatNewestAt::Top;
    // Neueste (letzte) bei 0, die vorige bei 115; die älteste (230 + 100 > 250) passt nicht
    ChatBoxLayout box = chatBoxLayout({100, 100, 100}, p);
    QCOMPARE(box.first, 1);
    QCOMPARE(box.tops, (QList<double>{115, 0}));
    // Unterschiedliche Höhen: tops bleibt älteste zuerst
    box = chatBoxLayout({40, 30, 20}, p);
    QCOMPARE(box.first, 0);
    QCOMPARE(box.tops, (QList<double>{80, 35, 0}));
    // Passt genau
    p.boxHeight = 215;
    box = chatBoxLayout({100, 100}, p);
    QCOMPARE(box.first, 0);
    QCOMPARE(box.tops, (QList<double>{115, 0}));
    // Eine ältere, die nicht passt, beendet die Liste, auch wenn eine noch ältere kleiner ist
    box = chatBoxLayout({10, 200, 100}, p);
    QCOMPARE(box.first, 2);
    QCOMPARE(box.tops, (QList<double>{0}));
    // Höchstzahl
    p.boxHeight = 1000;
    p.maxMessages = 2;
    box = chatBoxLayout({10, 20, 30, 40}, p);
    QCOMPARE(box.first, 2);
    QCOMPARE(box.tops, (QList<double>{55, 0}));
    // Neueste höher als der Kasten: keine
    p.maxMessages = 0;
    p.boxHeight = 50;
    box = chatBoxLayout({10, 60}, p);
    QCOMPARE(box.count(), 0);
    QCOMPARE(box.first, 2);
    QCOMPARE(chatBoxLayout({}, p).count(), 0);
    // Gleiche Höhen wie unten: dieselben Nachrichten passen, nur gespiegelt
    p.boxHeight = 250;
    ChatLayoutParams bottom = p;
    bottom.newestAt = ChatNewestAt::Bottom;
    QCOMPARE(chatBoxLayout({100, 100, 100}, p).first, chatBoxLayout({100, 100, 100}, bottom).first);
}

void TestChatUmbruch::paramsEquality()
{
    // Grundlage für «neu rechnen, wenn sich Grösse, Schrift oder Kasten ändert»
    ChatLayoutParams a = params(520);
    ChatLayoutParams b = a;
    QVERIFY(a == b);
    b.fontSize = 27;
    QVERIFY(!(a == b));
    b = a;
    b.boxWidth = 521;
    QVERIFY(!(a == b));
    b = a;
    b.newestAt = ChatNewestAt::Top; // P17 C1
    QVERIFY(!(a == b));
}

// Messung: Breite, die Qt zeichnet (QFontMetricsF mit Kerning, ohne Hinting, wie
// SourceRenderer::drawText), gegen die Breite des Kerns. Die Reserve muss die grösste Abweichung
// decken: Qt/Kern ≤ 1/kWrapReserve.
void TestChatUmbruch::qtDeviation()
{
    struct Face
    {
        const char *file;
        QFont::Weight weight;
    };
    double maxRatio = 0, minRatio = 10, maxExcess = 0;
    QString worst;
    QStringList texts = measureTexts();
    for (const QString &name : {QStringLiteral("chat_message.json"), QStringLiteral("chat_antwort.json"),
                                QStringLiteral("chat_hervorgehoben.json"),
                                QStringLiteral("chat_ohne_emote.json"), QStringLiteral("chat_vip.json"),
                                QStringLiteral("chat_user_intro.json")})
        texts.append(feedMessage(name).text);
    for (const Face face : {Face{"BeVietnamPro-Regular.ttf", QFont::Normal},
                            Face{"BeVietnamPro-SemiBold.ttf", QFont::DemiBold}}) {
        const QByteArray data = fontData(face.file);
        const ChatFont core = chatFont(face.file);
        const int id = QFontDatabase::addApplicationFontFromData(data);
        QVERIFY(id >= 0);
        QFont qt(QFontDatabase::applicationFontFamilies(id).first());
        qt.setWeight(face.weight);
        qt.setHintingPreference(QFont::PreferNoHinting);
        for (const int size : {12, 18, 26, 40, 64, 120}) {
            qt.setPixelSize(size);
            // Qt nimmt dieselbe Datei
            QCOMPARE(QRawFont::fromFont(qt).fontTable("head"), sfntTable(data, "head"));
            const QFontMetricsF metrics(qt);
            for (const QString &t : std::as_const(texts)) {
                const double coreWidth = chatTextWidth(core.widths, t, size);
                const double qtWidth = metrics.horizontalAdvance(t);
                const double ratio = qtWidth / coreWidth;
                if (ratio > maxRatio) {
                    maxRatio = ratio;
                    worst = QStringLiteral("%1 %2 px «%3»").arg(QLatin1String(face.file)).arg(size).arg(t);
                }
                minRatio = std::min(minRatio, ratio);
                maxExcess = std::max(maxExcess, qtWidth - coreWidth);
            }
        }
        // Emoji: Qt zeichnet mit der Ersatzschrift des Systems; nur gemeldet (hängt vom System ab)
        qt.setPixelSize(26);
        qInfo("%s: Emoji U+1F600 bei 26 px: Qt %.2f px, Schätzung Kern %.2f px", face.file,
              QFontMetricsF(qt).horizontalAdvance(QStringLiteral("\U0001F600")),
              chatTextWidth(core.widths, u"\U0001F600", 26));
    }
    qInfo("Qt/Kern: kleinster Faktor %.5f, grösster %.5f (%s), grösster Überschuss %.3f px; "
          "Reserve %.2f deckt bis %.5f",
          minRatio, maxRatio, qPrintable(worst), maxExcess, chatlayout::kWrapReserve,
          1 / chatlayout::kWrapReserve);
    QVERIFY2(maxRatio * chatlayout::kWrapReserve <= 1.0, qPrintable(worst));
}

// Umgebrochene Zeilen, mit Qt gemessen, bleiben im Kasten
void TestChatUmbruch::qtLinesInsideBox()
{
    const QByteArray data = fontData("BeVietnamPro-Regular.ttf");
    const ChatFont core = chatFont("BeVietnamPro-Regular.ttf");
    const int id = QFontDatabase::addApplicationFontFromData(data);
    QVERIFY(id >= 0);
    QFont qt(QFontDatabase::applicationFontFamilies(id).first());
    qt.setHintingPreference(QFont::PreferNoHinting);
    int lines = 0;
    double closest = 1e9;
    for (const int size : {14, 26, 48}) {
        qt.setPixelSize(size);
        const QFontMetricsF metrics(qt);
        for (const int boxWidth : {180, 320, 520, 900}) {
            const ChatLayoutParams p = params(boxWidth, size);
            for (const QString &t : measureTexts()) {
                const ChatMessageLayout l =
                    layoutChatMessage(textMessage(t), m_index, core, core, p, true);
                for (const ChatLayoutLine &line : l.lines) {
                    const ChatLayoutRun &run = line.runs.last();
                    const double right = run.x + metrics.horizontalAdvance(run.text);
                    QVERIFY2(right <= boxWidth,
                             qPrintable(QStringLiteral("%1 px, Kasten %2: «%3» endet bei %4")
                                            .arg(size).arg(boxWidth).arg(run.text).arg(right)));
                    closest = std::min(closest, boxWidth - right);
                    ++lines;
                }
            }
        }
    }
    qInfo("%d Zeilen mit Qt gemessen, kleinster Rand rechts %.2f px", lines, closest);
}

QTEST_MAIN(TestChatUmbruch)
#include "tst_chatumbruch.moc"
