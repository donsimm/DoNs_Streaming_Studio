// P16 A2: ChatFeed ohne Qt Gui (Plan 4.2, 4.3): Filter, Höchstzahl, Moderation, Namensfarbe,
// Zeiten für Einblenden und Ausblenden, Marke demo. Twitch-Ereignisse aus den Testnachrichten von
// EventSub (tests/daten/twitch/), YouTube nachgestellt nach Plan 3.5.

#include "chatfeed.h"
#include "eventsubprotocol.h"

#include <QFile>
#include <QJsonArray>
#include <QSet>
#include <QTest>

using namespace dss;
using events::Event;

namespace {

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

// Twitch-Nachricht wie chat_message.json mit eigener Kennung und eigenem Absender
Event twitchMessage(const QString &messageId, const QString &userId = QStringLiteral("100000101"))
{
    Event e = twitchEvent(QStringLiteral("chat_message.json"));
    e.data[QStringLiteral("message_id")] = messageId;
    e.data[QStringLiteral("user_id")] = userId;
    return e;
}

Event youTubeEvent(const QString &type, const QJsonObject &data)
{
    Event e;
    e.type = type;
    e.origin = QStringLiteral("youtube");
    e.data = data;
    return e;
}

Event youTubeMessage(const QString &messageId, const QString &userId = QStringLiteral("UCtest0001"))
{
    return youTubeEvent(QStringLiteral("youtube.chat_message"),
                        {{QStringLiteral("message_id"), messageId},
                         {QStringLiteral("user_id"), userId},
                         {QStringLiteral("user_name"), QStringLiteral("Kanal Eins")},
                         {QStringLiteral("text"), QStringLiteral("Grüezi aus YouTube")}});
}

ChatProperties properties(ChatPlatforms platforms, int maxMessages = 0, int fadeAfterS = 60)
{
    ChatProperties p;
    p.platforms = platforms;
    p.maxMessages = maxMessages;
    p.fadeAfterS = fadeAfterS;
    return p;
}

QStringList ids(const ChatFeed &feed)
{
    QStringList result;
    for (const ChatFeedMessage &m : feed.messages())
        result << m.messageId;
    return result;
}

} // namespace

class TestChatFeed : public QObject
{
    Q_OBJECT

private slots:
    void twitchMessage_fields();
    void youTubeMessage_fields();
    void youTubeMessage_palette();
    void firstMessage_onlyOnce();
    void botMessage_shown();
    void otherTypes_ignored();
    void platformFilter();
    void maxMessages();
    void moderation_twitch();
    void moderation_youTube();
    void nameColor_data();
    void nameColor();
    void defaultColors_liftedAndStable();
    void liftKeepsHue();
    void opacity();
    void riseProgress();
    void expiryAndNextChange();
    void demoMarker();
};

void TestChatFeed::twitchMessage_fields()
{
    ChatFeed feed;
    QVERIFY(feed.add(twitchEvent(QStringLiteral("chat_message.json")), 1000));
    QCOMPARE(feed.messages().size(), 1);
    const ChatFeedMessage &m = feed.messages().first();
    QCOMPARE(m.platform, ChatPlatform::Twitch);
    QCOMPARE(m.messageId, QStringLiteral("chat-0010"));
    QCOMPARE(m.userId, QStringLiteral("100000101"));
    QCOMPARE(m.userName, QStringLiteral("Zuschauer_Eins"));
    QCOMPARE(m.nameColor, QStringLiteral("#1E90FF")); // hell genug, bleibt
    QVERIFY(!m.text.isEmpty());
    QVERIFY(!m.fragments.isEmpty());
    QCOMPARE(m.arrivedMs, 1000);
    QVERIFY(!m.demo);
}

void TestChatFeed::youTubeMessage_fields()
{
    ChatFeed feed;
    QVERIFY(feed.add(youTubeMessage(QStringLiteral("yt-1")), 5));
    const ChatFeedMessage &m = feed.messages().first();
    QCOMPARE(m.platform, ChatPlatform::YouTube);
    QCOMPARE(m.userName, QStringLiteral("Kanal Eins"));
    QCOMPARE(m.fragments.size(), 1);
    QCOMPARE(m.fragments.first().type, QStringLiteral("text"));
    QCOMPARE(m.fragments.first().text, QStringLiteral("Grüezi aus YouTube"));
    // YouTube hat keine Farbe: Standardfarbe nach Kanal-ID
    QCOMPARE(m.nameColor, chatNameColor(QString(), QStringLiteral("UCtest0001")));
}

void TestChatFeed::youTubeMessage_palette()
{
    // P16 A13: Farbe und Fragmente gibt es nur bei Twitch; steht so etwas in einem YouTube-Ereignis,
    // gilt es nicht. Farbe aus der Liste nach Kanal-ID, hell genug, fest für denselben Kanal.
    Event e = youTubeMessage(QStringLiteral("yt-1"), QStringLiteral("UCdunkel"));
    e.data[QStringLiteral("color")] = QStringLiteral("#000080");
    e.data[QStringLiteral("fragments")] = QJsonArray{QJsonObject{{QStringLiteral("type"), QStringLiteral("emote")},
                                                                 {QStringLiteral("text"), QStringLiteral("Kappa")}}};
    ChatFeed feed;
    QVERIFY(feed.add(e, 0));
    QVERIFY(feed.add(youTubeMessage(QStringLiteral("yt-2"), QStringLiteral("UCdunkel")), 1));
    const ChatFeedMessage &m = feed.messages().first();
    QCOMPARE(m.nameColor, chatNameColor(QString(), QStringLiteral("UCdunkel")));
    QVERIFY(chatDefaultNameColors().contains(chatDefaultNameColor(QStringLiteral("UCdunkel"))));
    QVERIFY(oklabLightness(m.nameColor) >= 0.62);
    QCOMPARE(feed.messages().last().nameColor, m.nameColor);
    QCOMPARE(m.fragments.size(), 1);
    QCOMPARE(m.fragments.first().type, QStringLiteral("text"));
    QCOMPARE(m.fragments.first().text, QStringLiteral("Grüezi aus YouTube"));
}

void TestChatFeed::firstMessage_onlyOnce()
{
    ChatFeed feed;
    Event message = twitchEvent(QStringLiteral("chat_message.json"));
    Event first = message;
    first.type = QStringLiteral("twitch.first_message");
    QVERIFY(feed.add(message, 0));
    QVERIFY(!feed.add(first, 1));
    QCOMPARE(feed.messages().size(), 1);
    // Gleiche Kennung auf der anderen Plattform ist eine andere Nachricht
    QVERIFY(feed.add(youTubeMessage(QStringLiteral("chat-0010")), 2));
    QCOMPARE(feed.messages().size(), 2);
}

void TestChatFeed::botMessage_shown()
{
    // Entscheid Lotse 7: Nachrichten des Bots stehen im Chat
    ChatFeed feed;
    const Event bot = twitchEvent(QStringLiteral("chat_bot.json"));
    QVERIFY(bot.data.value(QStringLiteral("is_bot_account")).toBool());
    QVERIFY(feed.add(bot, 0));
    QCOMPARE(feed.messages().first().userName, QStringLiteral("TestBot"));
    // Ohne eigene Farbe: Standardfarbe, angehoben
    QCOMPARE(feed.messages().first().nameColor, chatNameColor(QString(), QStringLiteral("100000002")));
}

void TestChatFeed::otherTypes_ignored()
{
    ChatFeed feed;
    Event sent = twitchEvent(QStringLiteral("chat_message.json"));
    sent.type = QStringLiteral("twitch.chat_sent"); // Echo kommt als chat_message
    QVERIFY(!feed.add(sent, 0));
    QVERIFY(!feed.add(twitchEvent(QStringLiteral("follow.json")), 0));
    QVERIFY(!feed.add(twitchEvent(QStringLiteral("chat_geleert.json")), 0)); // leer: nichts geändert
    QVERIFY(feed.messages().isEmpty());
}

void TestChatFeed::platformFilter()
{
    ChatFeed feed;
    QVERIFY(!feed.setProperties(properties(ChatPlatforms::Twitch)));
    QVERIFY(feed.add(twitchMessage(QStringLiteral("t1")), 0));
    QVERIFY(!feed.add(youTubeMessage(QStringLiteral("y1")), 0));
    QCOMPARE(ids(feed), QStringList{QStringLiteral("t1")});

    feed.setProperties(properties(ChatPlatforms::YouTube));
    QVERIFY(feed.messages().isEmpty());
    QVERIFY(!feed.add(twitchMessage(QStringLiteral("t2")), 0));
    QVERIFY(feed.add(youTubeMessage(QStringLiteral("y2")), 0));

    QVERIFY(!feed.setProperties(properties(ChatPlatforms::Both)));
    QVERIFY(feed.add(twitchMessage(QStringLiteral("t3")), 0));
    QCOMPARE(ids(feed), (QStringList{QStringLiteral("y2"), QStringLiteral("t3")}));
    // Wechsel auf Twitch entfernt YouTube
    QVERIFY(feed.setProperties(properties(ChatPlatforms::Twitch)));
    QCOMPARE(ids(feed), QStringList{QStringLiteral("t3")});
}

void TestChatFeed::maxMessages()
{
    ChatFeed feed;
    for (int i = 0; i < 60; ++i)
        QVERIFY(feed.add(twitchMessage(QStringLiteral("m%1").arg(i)), i));
    QCOMPARE(feed.messages().size(), chatfeed::kMaxMessages);
    QCOMPARE(feed.messages().first().messageId, QStringLiteral("m10")); // älteste fielen weg
    QCOMPARE(feed.messages().last().messageId, QStringLiteral("m59"));

    // Höchstzahl der Quelle: kürzt sofort, älteste zuerst
    QVERIFY(feed.setProperties(properties(ChatPlatforms::Both, 3)));
    QCOMPARE(ids(feed), (QStringList{QStringLiteral("m57"), QStringLiteral("m58"), QStringLiteral("m59")}));
    QVERIFY(feed.add(twitchMessage(QStringLiteral("m60")), 60));
    QCOMPARE(ids(feed), (QStringList{QStringLiteral("m58"), QStringLiteral("m59"), QStringLiteral("m60")}));
    // Mehr als 50 gilt als 50
    feed.setProperties(properties(ChatPlatforms::Both, 500));
    for (int i = 61; i < 120; ++i)
        feed.add(twitchMessage(QStringLiteral("m%1").arg(i)), i);
    QCOMPARE(feed.messages().size(), chatfeed::kMaxMessages);
}

void TestChatFeed::moderation_twitch()
{
    ChatFeed feed;
    feed.add(twitchMessage(QStringLiteral("chat-0001"), QStringLiteral("100000101")), 0);
    feed.add(twitchMessage(QStringLiteral("chat-0002"), QStringLiteral("100000102")), 0);
    feed.add(twitchMessage(QStringLiteral("chat-0003"), QStringLiteral("100000102")), 0);
    feed.add(twitchMessage(QStringLiteral("chat-0004"), QStringLiteral("100000101")), 0);
    feed.add(youTubeMessage(QStringLiteral("chat-0001"), QStringLiteral("100000102")), 0);

    // Nachricht gelöscht (chat-0001 von 100000101); die YouTube-Nachricht mit derselben Kennung bleibt
    QVERIFY(feed.add(twitchEvent(QStringLiteral("chat_nachricht_geloescht.json")), 10));
    QCOMPARE(ids(feed), (QStringList{QStringLiteral("chat-0002"), QStringLiteral("chat-0003"),
                                     QStringLiteral("chat-0004"), QStringLiteral("chat-0001")}));
    QVERIFY(!feed.add(twitchEvent(QStringLiteral("chat_nachricht_geloescht.json")), 11));

    // Bann oder Timeout von 100000102: alle Twitch-Nachrichten dieses Nutzers
    QVERIFY(feed.add(twitchEvent(QStringLiteral("chat_nutzer_geleert.json")), 12));
    QCOMPARE(ids(feed), (QStringList{QStringLiteral("chat-0004"), QStringLiteral("chat-0001")}));

    // Chat geleert: alle Twitch-Nachrichten, YouTube bleibt
    QVERIFY(feed.add(twitchEvent(QStringLiteral("chat_geleert.json")), 13));
    QCOMPARE(feed.messages().size(), 1);
    QCOMPARE(feed.messages().first().platform, ChatPlatform::YouTube);
}

void TestChatFeed::moderation_youTube()
{
    ChatFeed feed;
    feed.add(youTubeMessage(QStringLiteral("y1"), QStringLiteral("UCa")), 0);
    feed.add(youTubeMessage(QStringLiteral("y2"), QStringLiteral("UCb")), 0);
    feed.add(youTubeMessage(QStringLiteral("y3"), QStringLiteral("UCb")), 0);
    feed.add(twitchMessage(QStringLiteral("t1"), QStringLiteral("UCb")), 0);

    QVERIFY(feed.add(youTubeEvent(QStringLiteral("youtube.message_deleted"),
                                  {{QStringLiteral("message_id"), QStringLiteral("y1")}}), 1));
    QCOMPARE(ids(feed), (QStringList{QStringLiteral("y2"), QStringLiteral("y3"), QStringLiteral("t1")}));
    QVERIFY(feed.add(youTubeEvent(QStringLiteral("youtube.user_banned"),
                                  {{QStringLiteral("user_id"), QStringLiteral("UCb")},
                                   {QStringLiteral("ban_type"), QStringLiteral("temporary")},
                                   {QStringLiteral("duration_s"), 300}}), 2));
    QCOMPARE(ids(feed), QStringList{QStringLiteral("t1")});

    // P16 A13: dauerhafter Bann ebenso; unbekannte Kennung oder leerer Kanal ändern nichts
    feed.add(youTubeMessage(QStringLiteral("y4"), QStringLiteral("UCc")), 3);
    QVERIFY(!feed.add(youTubeEvent(QStringLiteral("youtube.message_deleted"),
                                   {{QStringLiteral("message_id"), QStringLiteral("gibt-es-nicht")}}), 4));
    QVERIFY(!feed.add(youTubeEvent(QStringLiteral("youtube.user_banned"),
                                   {{QStringLiteral("user_id"), QString()}, {QStringLiteral("ban_type"), QStringLiteral("permanent")}}), 4));
    QVERIFY(feed.add(youTubeEvent(QStringLiteral("youtube.user_banned"),
                                  {{QStringLiteral("user_id"), QStringLiteral("UCc")},
                                   {QStringLiteral("ban_type"), QStringLiteral("permanent")},
                                   {QStringLiteral("duration_s"), QJsonValue::Null}}), 5));
    QCOMPARE(ids(feed), QStringList{QStringLiteral("t1")});
}

void TestChatFeed::nameColor_data()
{
    QTest::addColumn<QString>("eventColor");
    QTest::addColumn<QString>("expected"); // leer: nur L ≥ 0,62 prüfen

    QTest::newRow("hell bleibt") << QStringLiteral("#FF69B4") << QStringLiteral("#FF69B4");
    QTest::newRow("Kleinbuchstaben") << QStringLiteral("#ff69b4") << QStringLiteral("#FF69B4");
    QTest::newRow("mit Alpha") << QStringLiteral("#FF69B480") << QStringLiteral("#FF69B4");
    QTest::newRow("weiss") << QStringLiteral("#FFFFFF") << QStringLiteral("#FFFFFF");
    QTest::newRow("schwarz") << QStringLiteral("#000000") << QString();
    QTest::newRow("blau") << QStringLiteral("#0000FF") << QString();
    QTest::newRow("dunkelrot") << QStringLiteral("#8B0000") << QString();
    QTest::newRow("dunkelgruen") << QStringLiteral("#008000") << QString();
}

void TestChatFeed::nameColor()
{
    QFETCH(QString, eventColor);
    QFETCH(QString, expected);
    const QString color = chatNameColor(eventColor, QStringLiteral("100000101"));
    if (!expected.isEmpty())
        QCOMPARE(color, expected);
    const double l = oklabLightness(color);
    QVERIFY2(l >= chatfeed::kMinNameLightness, qPrintable(QStringLiteral("%1 → %2, L %3").arg(eventColor, color).arg(l)));
    // Angehoben wird nur so weit wie nötig
    if (oklabLightness(eventColor) < chatfeed::kMinNameLightness)
        QVERIFY2(l < chatfeed::kMinNameLightness + 0.01, qPrintable(QStringLiteral("L %1").arg(l)));
}

void TestChatFeed::defaultColors_liftedAndStable()
{
    QCOMPARE(chatDefaultNameColors().size(), 15);
    QCOMPARE(chatDefaultNameColor(QStringLiteral("100000104")), chatDefaultNameColor(QStringLiteral("100000104")));
    // Verschiedene Kennungen verteilen sich über die Liste (FNV-1a ist fest, Werte nachgerechnet)
    QSet<QString> used;
    for (int i = 0; i < 200; ++i)
        used.insert(chatDefaultNameColor(QString::number(100000000 + i)));
    QCOMPARE(used.size(), 15);
    for (const QString &c : chatDefaultNameColors()) {
        QVERIFY2(oklabLightness(c) >= 0, qPrintable(c));
        QVERIFY2(oklabLightness(liftLightness(c)) >= chatfeed::kMinNameLightness, qPrintable(c));
    }
    // Ungültige Ereignisfarbe: Standardfarbe
    QCOMPARE(chatNameColor(QStringLiteral("blau"), QStringLiteral("100000104")),
             liftLightness(chatDefaultNameColor(QStringLiteral("100000104"))));
    QCOMPARE(liftLightness(QStringLiteral("#12345")), QString());
    QCOMPARE(oklabLightness(QStringLiteral("#GG0000")), -1.0);
}

void TestChatFeed::liftKeepsHue()
{
    // Farbton bleibt: der stärkste Kanal bleibt der stärkste
    const auto channels = [](const QString &c) {
        return QList<int>{c.mid(1, 2).toInt(nullptr, 16), c.mid(3, 2).toInt(nullptr, 16), c.mid(5, 2).toInt(nullptr, 16)};
    };
    const QList<int> blue = channels(liftLightness(QStringLiteral("#0000FF")));
    QVERIFY(blue[2] > blue[0] && blue[2] > blue[1]);
    const QList<int> red = channels(liftLightness(QStringLiteral("#8B0000")));
    QVERIFY(red[0] > red[1] && red[0] > red[2]);
    // Grau bleibt grau
    const QList<int> grey = channels(liftLightness(QStringLiteral("#202020")));
    QVERIFY(qAbs(grey[0] - grey[1]) <= 1 && qAbs(grey[1] - grey[2]) <= 1);
}

void TestChatFeed::opacity()
{
    QCOMPARE(chatMessageOpacity(1000, 1000, 60), 0.0);
    QCOMPARE(chatMessageOpacity(1000, 1125, 60), 0.5);
    QCOMPARE(chatMessageOpacity(1000, 1250, 60), 1.0);
    QCOMPARE(chatMessageOpacity(1000, 900, 60), 0.0); // Uhr vor dem Eintreffen
    QCOMPARE(chatMessageOpacity(1000, 61000, 60), 1.0); // Beginn des Ausblendens
    QCOMPARE(chatMessageOpacity(1000, 61500, 60), 0.5);
    QCOMPARE(chatMessageOpacity(1000, 62000, 60), 0.0);
    QCOMPARE(chatMessageOpacity(1000, 99000000, 0), 1.0); // 0 = nie ausblenden
}

void TestChatFeed::riseProgress()
{
    QCOMPARE(chatEaseOut(0), 0.0);
    QCOMPARE(chatEaseOut(0.5), 0.875);
    QCOMPARE(chatEaseOut(1), 1.0);
    QCOMPARE(chatEaseOut(2), 1.0);
    QCOMPARE(chatRiseProgress(1000, 1000), 0.0);
    QCOMPARE(chatRiseProgress(1000, 1125), 0.875);
    QCOMPARE(chatRiseProgress(1000, 1250), 1.0);
}

void TestChatFeed::expiryAndNextChange()
{
    ChatFeed feed;
    feed.setProperties(properties(ChatPlatforms::Both, 0, 10));
    QCOMPARE(feed.nextChangeMs(0), -1);
    feed.add(twitchMessage(QStringLiteral("a")), 0);
    feed.add(twitchMessage(QStringLiteral("b")), 5000);
    QCOMPARE(feed.nextChangeMs(100), 100);     // a blendet ein
    QCOMPARE(feed.nextChangeMs(5100), 5100);   // b blendet ein
    QCOMPARE(feed.nextChangeMs(6000), 10000);  // a beginnt auszublenden
    QCOMPARE(feed.nextChangeMs(10500), 10500); // a blendet aus
    QVERIFY(!feed.removeExpired(10999));
    QVERIFY(feed.removeExpired(11000));
    QCOMPARE(ids(feed), QStringList{QStringLiteral("b")});
    QCOMPARE(feed.nextChangeMs(11000), 15000);
    QVERIFY(feed.removeExpired(16000));
    QVERIFY(feed.messages().isEmpty());

    // 0 = nie: nichts läuft ab, nach dem Einblenden steht nichts an
    feed.setProperties(properties(ChatPlatforms::Both, 0, 0));
    feed.add(twitchMessage(QStringLiteral("c")), 0);
    QVERIFY(!feed.removeExpired(99000000));
    QCOMPARE(feed.nextChangeMs(300), -1);
}

void TestChatFeed::demoMarker()
{
    // Probelauf: wie echte Nachrichten gezeigt, Marke wird mitgeführt
    ChatFeed feed;
    Event demo = twitchMessage(QStringLiteral("d1"));
    demo.data[QLatin1String(chatfeed::kDemoField)] = true;
    QVERIFY(feed.add(demo, 0));
    QVERIFY(feed.add(twitchMessage(QStringLiteral("r1")), 0));
    QCOMPARE(feed.messages().size(), 2);
    QVERIFY(feed.messages().at(0).demo);
    QVERIFY(!feed.messages().at(1).demo);
    // Moderation gilt auch für Probelauf-Nachrichten
    Event deleted = twitchEvent(QStringLiteral("chat_nachricht_geloescht.json"));
    deleted.data[QStringLiteral("message_id")] = QStringLiteral("d1");
    QVERIFY(feed.add(deleted, 1));
    QCOMPARE(ids(feed), QStringList{QStringLiteral("r1")});
}

QTEST_GUILESS_MAIN(TestChatFeed)
#include "tst_chatfeed.moc"
