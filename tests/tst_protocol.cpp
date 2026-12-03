// Prüft Lesen und Schreiben aller Nachrichten der Schnittstelle Kern–Fenster ohne Qt Gui
// (P07, Teil D; docs/08-kern-schnittstelle.md).

#include "actionprotocol.h"
#include "browsersource.h"
#include "overlayjson.h"
#include "protocol.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>

using namespace dss;

namespace {

// Durch eine Zeile und zurück, wie über die Verbindung.
QJsonObject roundTrip(const QJsonObject &message)
{
    const QByteArray line = encodeMessage(message);
    if (!line.endsWith('\n') || line.count('\n') != 1)
        return {};
    QJsonObject back;
    QString error;
    if (!decodeMessage(line.chopped(1), &back, &error))
        return {};
    return back;
}

Overlay sampleOverlay()
{
    Overlay o;
    o.id = QUuid::fromString(QStringLiteral("db7f47a9-dee3-4de5-b056-40b5b3507607"));
    o.name = QStringLiteral("Überblick Start");
    o.address = QStringLiteral("ueberblick-start");
    o.width = 1920;
    o.height = 1080;
    Source text;
    text.id = QUuid::fromString(QStringLiteral("24b4efb3-8bde-45fe-af64-75f947cbdb95"));
    text.kind = SourceKind::Text;
    text.name = QStringLiteral("Text: Willkommen");
    text.x = -40;
    text.y = 900;
    text.width = 800;
    text.height = 140;
    text.rotation = 125;
    text.visible = false;
    text.text.content = QStringLiteral("Willkommen\nZweite Zeile");
    text.text.fontFile =
        QStringLiteral("media/57f73e11f51999432bf7ab22ce55b6f945d5eca1bf824404cfa9ec2e3718c84e.ttf");
    Source video;
    video.id = QUuid::fromString(QStringLiteral("b814d820-5d53-42a8-9683-ef3419cf4d7e"));
    video.kind = SourceKind::Video;
    video.name = QStringLiteral("alpha.webm");
    video.width = 512;
    video.height = 512;
    video.loop = true;
    video.holdAtEnd = true; // P09; mit loop ohne Wirkung, bleibt aber gespeichert
    video.file =
        QStringLiteral("media/09445b269e30ac5f3eddf936bc7a19a960ea82dbcd9ebfcc17ff5acace4c7bdf.webm");
    o.sources = {video, text};
    return o;
}

} // namespace

class TestProtocol : public QObject
{
    Q_OBJECT

private slots:
    void lineHasNoInnerNewline()
    {
        // Zeilenwechsel im Text eines Overlays wird im JSON als \n geschrieben, nie als Byte 0x0A.
        const QByteArray line = encodeMessage(overlayMessage(msg::kOverlay, sampleOverlay(), {}));
        QCOMPARE(line.count('\n'), 1);
        QVERIFY(line.endsWith('\n'));
        QVERIFY(line.contains("Willkommen\\nZweite Zeile"));
    }

    void decodeErrors_data()
    {
        QTest::addColumn<QByteArray>("line");
        QTest::newRow("kein JSON") << QByteArray("hallo");
        QTest::newRow("Liste") << QByteArray("[1,2]");
        QTest::newRow("ohne type") << QByteArray("{\"id\":1}");
        QTest::newRow("type keine Zahl") << QByteArray("{\"type\":5}");
        QTest::newRow("type leer") << QByteArray("{\"type\":\"\"}");
        QTest::newRow("leer") << QByteArray();
    }

    void decodeErrors()
    {
        QFETCH(QByteArray, line);
        QJsonObject o;
        QString error;
        QVERIFY(!decodeMessage(line, &o, &error));
        QVERIFY(!error.isEmpty());
    }

    void lineSplitter()
    {
        LineSplitter s;
        QByteArray line;
        s.append("{\"type\":\"a\"}\n{\"ty");
        QCOMPARE(s.next(&line), LineSplitter::Result::Line);
        QCOMPARE(line, QByteArray("{\"type\":\"a\"}"));
        QCOMPARE(s.next(&line), LineSplitter::Result::None);
        s.append("pe\":\"b\"}\n\n");
        QCOMPARE(s.next(&line), LineSplitter::Result::Line);
        QCOMPARE(line, QByteArray("{\"type\":\"b\"}"));
        QCOMPARE(s.next(&line), LineSplitter::Result::Line);
        QCOMPARE(line, QByteArray());
        QCOMPARE(s.next(&line), LineSplitter::Result::None);
    }

    void lineSplitterTooLong()
    {
        LineSplitter s;
        QByteArray line;
        s.append(QByteArray(kMaxMessageBytes, 'x'));
        QCOMPARE(s.next(&line), LineSplitter::Result::None); // genau die Grenze, noch offen
        s.append("x");
        QCOMPARE(s.next(&line), LineSplitter::Result::TooLong);

        LineSplitter t;
        t.append(QByteArray(kMaxMessageBytes, 'y') + '\n');
        QCOMPARE(t.next(&line), LineSplitter::Result::Line); // genau 16 MiB sind erlaubt
        QCOMPARE(line.size(), kMaxMessageBytes);
    }

    void hello()
    {
        const Hello h{QStringLiteral("dss-core"), QStringLiteral("0.1.0"), kProtocolVersion};
        const QJsonObject o = roundTrip(helloMessage(h));
        QCOMPARE(messageType(o), QStringLiteral("hello"));
        Hello back;
        QString error;
        QVERIFY2(parseHello(o, &back, &error), qPrintable(error));
        QCOMPARE(back, h);
        QCOMPARE(o.value(QStringLiteral("protocol_version")).toInt(), 26); // seit P17b-3 (eine Farbwahl für alles)
        QVERIFY(!o.contains(QStringLiteral("data_dir")));

        // P09: Datenordner des Kerns für die Dateien der Quellen (nur vom Kern)
        const Hello core{QStringLiteral("dss-core"), QStringLiteral("0.1.0"), kProtocolVersion,
                         QStringLiteral("/home/nutzer/.local/share/dons-streaming-studio")};
        const QJsonObject withDir = roundTrip(helloMessage(core));
        QCOMPARE(withDir.value(QStringLiteral("data_dir")).toString(), core.dataDir);
        QVERIFY2(parseHello(withDir, &back, &error), qPrintable(error));
        QCOMPARE(back, core);
        QJsonObject bad = withDir;
        bad.insert(QStringLiteral("data_dir"), 5);
        QVERIFY(!parseHello(bad, &back, &error));
    }

    void helloInvalid()
    {
        Hello back;
        QString error;
        QJsonObject o = helloMessage({QStringLiteral("x"), QStringLiteral("1"), 1});
        o.remove(QStringLiteral("program"));
        QVERIFY(!parseHello(o, &back, &error));
        o = helloMessage({QStringLiteral("x"), QStringLiteral("1"), 1});
        o.insert(QStringLiteral("protocol_version"), 1.5);
        QVERIFY(!parseHello(o, &back, &error));
        o.insert(QStringLiteral("protocol_version"), 0);
        QVERIFY(!parseHello(o, &back, &error));
        // Unbekannte Felder werden übergangen.
        o.insert(QStringLiteral("protocol_version"), 3);
        o.insert(QStringLiteral("neu"), true);
        QVERIFY(parseHello(o, &back, &error));
        QCOMPARE(back.protocolVersion, 3);
    }

    void overlayList()
    {
        // Seit P08 (Version 2): Einträge in der Reihenfolge der Liste, mit Ordnern.
        const QList<OverlaySummary> list = {
            summarizeOverlay(sampleOverlay()),
            {QUuid::fromString(QStringLiteral("7be08f35-6885-4a95-9c32-939c45a688ea")),
             QStringLiteral("Chat Ecke"), QStringLiteral("chat-ecke"), 800, 600, 0, false}};
        QCOMPARE(list.first().sourceCount, 2);
        QCOMPARE(list.first().output, true); // P10 (E-24)
        OverlayLayout layout = layoutFromIds({list.at(0).id});
        ListEntry folder;
        folder.isFolder = true;
        folder.folder = {QUuid::fromString(QStringLiteral("5c0f9a1e-2b7d-4e43-9d5a-8f1e2c3b4a50")),
                         QStringLiteral("Szenen"), false, {list.at(1).id}};
        layout.entries.append(folder);
        const QJsonObject o = roundTrip(overlayListMessage(layout, list));
        QCOMPARE(messageType(o), QStringLiteral("overlay_list"));
        QVERIFY(o.value(QStringLiteral("list_error")).isNull());
        OverlayListData back;
        QString error;
        QVERIFY2(parseOverlayList(o, &back, &error), qPrintable(error));
        QCOMPARE(back.overlays, list);
        QCOMPARE(back.layout, layout);
        QCOMPARE(back.summary(list.at(1).id)->name, QStringLiteral("Chat Ecke"));
        QVERIFY(back.listError.isEmpty());
        // Meldung bei kaputter liste.json
        QVERIFY(parseOverlayList(roundTrip(overlayListMessage(layout, list, QStringLiteral("liste.json: kaputt"))),
                                 &back, &error));
        QCOMPARE(back.listError, QStringLiteral("liste.json: kaputt"));
        // Leere Liste
        QVERIFY(parseOverlayList(roundTrip(overlayListMessage({}, {})), &back, &error));
        QVERIFY(back.overlays.isEmpty());
        QVERIFY(back.layout.entries.isEmpty());
    }

    void overlayListInvalid()
    {
        OverlayListData back;
        QString error;
        const OverlaySummary summary = summarizeOverlay(sampleOverlay());
        QJsonObject o = overlayListMessage(layoutFromIds({summary.id}), {summary});
        QJsonArray a = o.value(QStringLiteral("entries")).toArray();
        QJsonObject entry = a.at(0).toObject();
        QJsonObject e = entry.value(QStringLiteral("overlay")).toObject();
        e.insert(QStringLiteral("width"), 0);
        entry.insert(QStringLiteral("overlay"), e);
        a.replace(0, entry);
        o.insert(QStringLiteral("entries"), a);
        QVERIFY(!parseOverlayList(o, &back, &error));
        QVERIFY(error.contains(QStringLiteral("entries[0]")));
        e.insert(QStringLiteral("width"), 10);
        e.insert(QStringLiteral("id"), QStringLiteral("{DB7F47A9-DEE3-4DE5-B056-40B5B3507607}"));
        entry.insert(QStringLiteral("overlay"), e);
        a.replace(0, entry);
        o.insert(QStringLiteral("entries"), a);
        QVERIFY(!parseOverlayList(o, &back, &error));
        // P10: output ist Pflicht und true/false
        e.insert(QStringLiteral("id"), summary.id.toString(QUuid::WithoutBraces));
        e.remove(QStringLiteral("output"));
        entry.insert(QStringLiteral("overlay"), e);
        a.replace(0, entry);
        o.insert(QStringLiteral("entries"), a);
        QVERIFY(!parseOverlayList(o, &back, &error));
        QVERIFY2(error.contains(QStringLiteral("output")), qPrintable(error));
        QVERIFY(!parseOverlayList(simpleMessage(msg::kOverlayList), &back, &error));
    }

    void overlayAndChanged_data()
    {
        QTest::addColumn<QString>("type");
        QTest::newRow("overlay") << QString::fromLatin1(msg::kOverlay);
        QTest::newRow("overlay_changed") << QString::fromLatin1(msg::kOverlayChanged);
    }

    void overlayAndChanged()
    {
        QFETCH(QString, type);
        const Overlay overlay = sampleOverlay();
        const QByteArray typeLatin = type.toLatin1();
        const MediaSizes sizes{{QStringLiteral("media/a.png"), QSize(640, 480)},
                               {QStringLiteral("media/b.webm"), QSize(1920, 1080)}};
        const QJsonObject o = roundTrip(overlayMessage(typeLatin.constData(), overlay, sizes));
        QCOMPARE(messageType(o), type);
        // Im Format der Overlay-Datei, also mit format_version.
        QCOMPARE(o.value(QStringLiteral("overlay")).toObject(), overlayToJson(overlay));
        QCOMPARE(o.value(QStringLiteral("media_sizes")).toObject().value(QStringLiteral("media/a.png")),
                 QJsonValue(QJsonObject{{QStringLiteral("width"), 640}, {QStringLiteral("height"), 480}}));
        Overlay back;
        MediaSizes backSizes;
        QString error;
        QVERIFY2(parseOverlayMessage(o, &back, &backSizes, &error), qPrintable(error));
        QCOMPARE(back, overlay);
        QCOMPARE(backSizes, sizes);
        // Leer ist erlaubt (Kern ohne MediaSizeReader, nur Text).
        QVERIFY2(parseOverlayMessage(roundTrip(overlayMessage(typeLatin.constData(), overlay, {})),
                                     &back, &backSizes, &error),
                 qPrintable(error));
        QVERIFY(backSizes.isEmpty());
    }

    // P16 G2 (Version 20): Overlays mit den Arten chat und background, alle Felder ausser dem
    // Standard, kommen unverändert durch overlay und overlay_changed.
    void overlayWithChatAndBackground()
    {
        Overlay overlay = sampleOverlay();
        Source background;
        background.id = QUuid::fromString(QStringLiteral("0b3c5a8e-7a51-4c55-9f0e-3e1b2a6d4c11"));
        background.kind = SourceKind::Background;
        background.name = QStringLiteral("Hintergrund");
        background.width = 1920;
        background.height = 1080;
        background.background = {120, 75, false, 30};
        Source chat;
        chat.id = QUuid::fromString(QStringLiteral("6f2d9c41-2b8e-4f0a-8d3c-5a7e1b9c0d22"));
        chat.kind = SourceKind::Chat;
        chat.name = QStringLiteral("Chat");
        chat.x = 1400;
        chat.y = 440;
        chat.width = 520;
        chat.height = 640;
        chat.chat.platforms = ChatPlatforms::Twitch;
        chat.chat.fontFile = overlay.sources.at(1).text.fontFile;
        chat.chat.nameFontFile =
            QStringLiteral("media/1111111111111111111111111111111111111111111111111111111111111111.ttf");
        chat.chat.fontSize = 32;
        chat.chat.maxMessages = 12;
        chat.chat.fadeAfterS = 0;
        chat.chat.textColor = QStringLiteral("#FF8800CC");
        chat.chat.shadow = false;
        chat.chat.platformIcon = false;
        overlay.sources.prepend(background);
        overlay.sources.append(chat);
        for (const char *type : {msg::kOverlay, msg::kOverlayChanged}) {
            const QJsonObject o = roundTrip(overlayMessage(type, overlay, {}));
            const QJsonArray sources = o.value(QStringLiteral("overlay")).toObject().value(QStringLiteral("sources")).toArray();
            QCOMPARE(sources.first().toObject().value(QStringLiteral("kind")).toString(), QStringLiteral("background"));
            QCOMPARE(sources.last().toObject().value(QStringLiteral("kind")).toString(), QStringLiteral("chat"));
            Overlay back;
            MediaSizes sizes;
            QString error;
            QVERIFY2(parseOverlayMessage(o, &back, &sizes, &error), qPrintable(error));
            QCOMPARE(back, overlay);
        }
    }

    // P17 G2 (Version 23): Overlay im Format 7 mit Farbfläche und Chat «oben» hin und zurück;
    // update_source mit changes.chat.newest_at und changes.color_area
    void overlayWithColorAreaAndNewestAt()
    {
        QVERIFY(kProtocolVersion >= 23); // seit P17 B1: 24 enthält alles aus 23
        Overlay overlay = sampleOverlay();
        Source area;
        area.id = QUuid::fromString(QStringLiteral("3a7c1e52-9d04-4b6f-8e21-5c0f7a9b3d44"));
        area.kind = SourceKind::ColorArea;
        area.name = QStringLiteral("Farbfläche");
        area.x = 628;
        area.y = 348;
        area.width = 664;
        area.height = 384;
        area.colorArea = {ColorAreaShape::Fill, 40, 0, true};
        Source chat;
        chat.id = QUuid::fromString(QStringLiteral("6f2d9c41-2b8e-4f0a-8d3c-5a7e1b9c0d22"));
        chat.kind = SourceKind::Chat;
        chat.name = QStringLiteral("Chat");
        chat.width = 520;
        chat.height = 640;
        chat.chat.fontFile = overlay.sources.at(1).text.fontFile;
        chat.chat.nameFontFile = chat.chat.fontFile;
        chat.chat.newestAt = ChatNewestAt::Top;
        overlay.sources.append(area);
        overlay.sources.append(chat);
        const QJsonObject o = roundTrip(overlayMessage(msg::kOverlayChanged, overlay, {}));
        const QJsonArray sources = o.value(QStringLiteral("overlay")).toObject().value(QStringLiteral("sources")).toArray();
        const QJsonObject a = sources.at(sources.size() - 2).toObject();
        QCOMPARE(a.value(QStringLiteral("kind")).toString(), QStringLiteral("color_area"));
        QCOMPARE(a.value(QStringLiteral("color_area")).toObject(),
                 QJsonObject({{QStringLiteral("shape"), QStringLiteral("fill")},
                              {QStringLiteral("border"), 40},
                              {QStringLiteral("radius"), 0},
                              {QStringLiteral("glow"), true}}));
        QCOMPARE(sources.last().toObject().value(QStringLiteral("chat")).toObject()
                     .value(QStringLiteral("newest_at")).toString(), QStringLiteral("top"));
        Overlay back;
        MediaSizes sizes;
        QString error;
        QVERIFY2(parseOverlayMessage(o, &back, &sizes, &error), qPrintable(error));
        QCOMPARE(back, overlay);

        // Änderungen hin und zurück, Namen wie in der Overlay-Datei
        SourceChanges c;
        c.chatNewestAt = ChatNewestAt::Top;
        c.colorAreaShape = ColorAreaShape::Fill;
        c.colorAreaBorder = 30;
        c.colorAreaRadius = 0;
        c.colorAreaGlow = true;
        const QJsonObject json = sourceChangesToJson(c);
        QCOMPARE(json, QJsonObject({{QStringLiteral("chat"),
                                     QJsonObject{{QStringLiteral("newest_at"), QStringLiteral("top")}}},
                                    {QStringLiteral("color_area"),
                                     QJsonObject{{QStringLiteral("shape"), QStringLiteral("fill")},
                                                 {QStringLiteral("border"), 30},
                                                 {QStringLiteral("radius"), 0},
                                                 {QStringLiteral("glow"), true}}}}));
        SourceChanges parsed;
        QVERIFY2(sourceChangesFromJson(json, &parsed, &error), qPrintable(error));
        QCOMPARE(parsed, c);
        // Ungültige Werte und unbekannte Felder werden abgewiesen
        const QList<QJsonObject> bad = {
            {{QStringLiteral("chat"), QJsonObject{{QStringLiteral("newest_at"), QStringLiteral("left")}}}},
            {{QStringLiteral("color_area"), QJsonObject{{QStringLiteral("shape"), QStringLiteral("ring")}}}},
            {{QStringLiteral("color_area"), QJsonObject{{QStringLiteral("glow"), 1}}}},
            {{QStringLiteral("color_area"), QJsonObject{{QStringLiteral("color"), QStringLiteral("#FF0000FF")}}}},
            {{QStringLiteral("color_area"), QStringLiteral("frame")}},
        };
        for (const QJsonObject &b : bad) {
            error.clear();
            QVERIFY(!sourceChangesFromJson(b, &parsed, &error));
            QVERIFY(!error.isEmpty());
        }
        // add_color_area_source hin und zurück
        ChangeRequest r;
        r.type = QString::fromLatin1(msg::kAddColorAreaSource);
        r.requestId = 7;
        r.overlayId = overlay.id;
        ChangeRequest rBack;
        QVERIFY2(parseChangeRequest(roundTrip(changeRequestMessage(r)), &rBack, &error), qPrintable(error));
        QCOMPARE(rBack.type, r.type);
        QCOMPARE(rBack.overlayId, overlay.id);
    }

    void overlayMediaSizesInvalid_data()
    {
        QTest::addColumn<QJsonValue>("value");
        QTest::newRow("fehlt") << QJsonValue(QJsonValue::Undefined);
        QTest::newRow("Liste") << QJsonValue(QJsonArray());
        const auto entry = [](const QJsonValue &width, const QJsonValue &height) {
            return QJsonValue(QJsonObject{
                {QStringLiteral("media/a.png"),
                 QJsonObject{{QStringLiteral("width"), width}, {QStringLiteral("height"), height}}}});
        };
        QTest::newRow("Breite 0") << entry(0, 10);
        QTest::newRow("Höhe negativ") << entry(10, -1);
        QTest::newRow("Bruchteil") << entry(10.5, 10);
        QTest::newRow("Text") << entry(QStringLiteral("10"), 10);
        QTest::newRow("kein Objekt")
            << QJsonValue(QJsonObject{{QStringLiteral("media/a.png"), 10}});
        QTest::newRow("Feld zu viel") << QJsonValue(QJsonObject{
            {QStringLiteral("media/a.png"),
             QJsonObject{{QStringLiteral("width"), 1}, {QStringLiteral("height"), 1},
                         {QStringLiteral("depth"), 1}}}});
    }

    void overlayMediaSizesInvalid()
    {
        QFETCH(QJsonValue, value);
        QJsonObject o = overlayMessage(msg::kOverlay, sampleOverlay(), {});
        if (value.isUndefined())
            o.remove(QStringLiteral("media_sizes"));
        else
            o.insert(QStringLiteral("media_sizes"), value);
        Overlay back;
        MediaSizes sizes;
        QString error;
        QVERIFY(!parseOverlayMessage(o, &back, &sizes, &error));
        QVERIFY(error.contains(QStringLiteral("media_sizes")));
    }

    void overlayHasNoToken()
    {
        // Regel 12: kein Feld für einen Token, an keiner Stelle des Overlays.
        const QByteArray line = encodeMessage(overlayMessage(msg::kOverlay, sampleOverlay(), {}));
        QVERIFY(!line.contains("token"));
    }

    void overlayInvalid()
    {
        Overlay back;
        QString error;
        MediaSizes sizes;
        QJsonObject o = overlayMessage(msg::kOverlay, sampleOverlay(), {});
        QJsonObject inner = o.value(QStringLiteral("overlay")).toObject();
        inner.insert(QStringLiteral("token"), QStringLiteral("x")); // unbekanntes Feld der Datei
        o.insert(QStringLiteral("overlay"), inner);
        QVERIFY(!parseOverlayMessage(o, &back, &sizes, &error));
        QVERIFY(!parseOverlayMessage(simpleMessage(msg::kOverlay), &back, &sizes, &error));
    }

    void overlayIdMessages_data()
    {
        QTest::addColumn<QString>("type");
        QTest::newRow("overlay_removed") << QString::fromLatin1(msg::kOverlayRemoved);
        QTest::newRow("get_overlay") << QString::fromLatin1(msg::kGetOverlay);
    }

    void overlayIdMessages()
    {
        QFETCH(QString, type);
        const QUuid id = sampleOverlay().id;
        const QByteArray typeLatin = type.toLatin1();
        const QJsonObject o = roundTrip(overlayIdMessage(typeLatin.constData(), id));
        QCOMPARE(messageType(o), type);
        QCOMPARE(o.value(QStringLiteral("id")).toString(),
                 QStringLiteral("db7f47a9-dee3-4de5-b056-40b5b3507607"));
        QUuid back;
        QString error;
        QVERIFY(parseOverlayId(o, &back, &error));
        QCOMPARE(back, id);
        QVERIFY(!parseOverlayId(simpleMessage(typeLatin.constData()), &back, &error));
    }

    void stats()
    {
        SystemStats s;
        s.cpuPercent = 4.104477611940299;
        s.ramUsedKiB = 3713872;
        s.ramTotalKiB = 32809248;
        s.lan = LanStats{QStringLiteral("enp3s0"), 1.056, 0.25};
        QJsonObject o = roundTrip(statsMessage(s));
        QCOMPARE(messageType(o), QStringLiteral("stats"));
        SystemStats back;
        QString error;
        QVERIFY2(parseStats(o, &back, &error), qPrintable(error));
        QCOMPARE(back, s);

        // Unbekannte Werte als null, das Feld ist trotzdem da.
        const SystemStats empty;
        o = roundTrip(statsMessage(empty));
        QVERIFY(o.contains(QStringLiteral("lan")) && o.value(QStringLiteral("lan")).isNull());
        QVERIFY(o.value(QStringLiteral("cpu_percent")).isNull());
        QVERIFY(parseStats(o, &back, &error));
        QCOMPARE(back, empty);
    }

    void statsInvalid()
    {
        SystemStats back;
        QString error;
        SystemStats s;
        s.cpuPercent = 50;
        QJsonObject o = statsMessage(s);
        o.remove(QStringLiteral("lan"));
        QVERIFY(!parseStats(o, &back, &error)); // Feld fehlt
        o = statsMessage(s);
        o.insert(QStringLiteral("cpu_percent"), 100.5);
        QVERIFY(!parseStats(o, &back, &error));
        o.insert(QStringLiteral("cpu_percent"), -1);
        QVERIFY(!parseStats(o, &back, &error));
        o = statsMessage(s);
        o.insert(QStringLiteral("ram_used_kib"), 1.5);
        QVERIFY(!parseStats(o, &back, &error));
        o = statsMessage(s);
        o.insert(QStringLiteral("lan"), QJsonObject{{QStringLiteral("interface"), QStringLiteral("x")}});
        QVERIFY(!parseStats(o, &back, &error));
        o.insert(QStringLiteral("lan"), 5);
        QVERIFY(!parseStats(o, &back, &error));
    }

    void connections()
    {
        ConnectionStates states;
        states.insert(Connection::Twitch, ConnectionState::Connected);
        states.insert(Connection::YouTube, ConnectionState::Connecting);
        states.insert(Connection::Obs, ConnectionState::Error);
        states.insert(Connection::Ndi, ConnectionState::Off);
        const QJsonObject o = roundTrip(connectionsMessage(states));
        QCOMPARE(messageType(o), QStringLiteral("connections"));
        QCOMPARE(o.value(QStringLiteral("twitch")).toString(), QStringLiteral("connected"));
        QCOMPARE(o.value(QStringLiteral("youtube")).toString(), QStringLiteral("connecting"));
        QCOMPARE(o.value(QStringLiteral("obs")).toString(), QStringLiteral("error"));
        QCOMPARE(o.value(QStringLiteral("ndi")).toString(), QStringLiteral("off"));
        ConnectionStates back;
        QString error;
        QVERIFY2(parseConnections(o, &back, &error), qPrintable(error));
        QCOMPARE(back, states);
        // Fehlende Verbindung im Hash: «off»
        QVERIFY(parseConnections(roundTrip(connectionsMessage({})), &back, &error));
        QCOMPARE(back.value(Connection::Obs), ConnectionState::Off);
        QJsonObject bad = o;
        bad.insert(QStringLiteral("obs"), QStringLiteral("grün"));
        QVERIFY(!parseConnections(bad, &back, &error));
        bad.remove(QStringLiteral("obs"));
        QVERIFY(!parseConnections(bad, &back, &error));
    }

    void quitRequestAndReply()
    {
        QCOMPARE(messageType(roundTrip(simpleMessage(msg::kQuitRequest))),
                 QStringLiteral("quit_request"));
        QCOMPARE(messageType(roundTrip(simpleMessage(msg::kGetOverlayList))),
                 QStringLiteral("get_overlay_list"));
        for (const QuitReply &r : {QuitReply{true, 0}, QuitReply{false, 2}}) {
            const QJsonObject o = roundTrip(quitReplyMessage(r));
            QCOMPARE(messageType(o), QStringLiteral("quit_reply"));
            QuitReply back;
            QString error;
            QVERIFY(parseQuitReply(o, &back, &error));
            QCOMPARE(back, r);
        }
        QuitReply back;
        QString error;
        QJsonObject o = quitReplyMessage({true, 0});
        o.insert(QStringLiteral("accepted"), 1);
        QVERIFY(!parseQuitReply(o, &back, &error));
    }

    void error()
    {
        for (const ErrorInfo &e : {ErrorInfo{QString::fromLatin1(err::kUnknownOverlay),
                                             QStringLiteral("Kein Overlay"),
                                             QStringLiteral("get_overlay")},
                                   ErrorInfo{QString::fromLatin1(err::kInvalidJson),
                                             QStringLiteral("kein JSON"), QString()}}) {
            const QJsonObject o = roundTrip(errorMessage(e));
            QCOMPARE(messageType(o), QStringLiteral("error"));
            QVERIFY(o.contains(QStringLiteral("request")));
            ErrorInfo back;
            QString error;
            QVERIFY(parseError(o, &back, &error));
            QCOMPARE(back, e);
        }
    }

    // P10c: Einstellungen und Zustand von OBS
    void obsMessages()
    {
        SettingsInfo info{{8081, QString()}, 1024, 32767, QStringLiteral("/tmp/kern.ini"), QString()};
        info.settings.obsEnabled = true;
        info.settings.obsHost = QStringLiteral("192.0.2.30");
        info.settings.obsPort = 4456;
        info.obsPasswordSet = true;
        SettingsInfo backInfo;
        QString error;
        const QJsonObject settings = settingsMessage(info);
        QVERIFY2(parseSettings(settings, &backInfo, &error), qPrintable(error));
        QCOMPARE(backInfo, info);
        for (const char *key : {"obs_enabled", "obs_host", "obs_port", "obs_password_set"}) {
            QJsonObject bad = settings;
            bad.remove(QLatin1String(key));
            QVERIFY2(!parseSettings(bad, &backInfo, &error), key);
        }

        SettingsUpdate update;
        update.requestId = 3;
        update.obsEnabled = false;
        update.obsHost = QStringLiteral("obs.local");
        update.obsPort = 4455;
        update.obsPassword = QString(); // leer = löschen, fehlt = behalten
        SettingsUpdate parsed;
        const QJsonObject sent = settingsUpdateMessage(update);
        QVERIFY2(parseSettingsUpdate(sent, &parsed, &error), qPrintable(error));
        QCOMPARE(parsed, update);
        QVERIFY(sent.contains(QStringLiteral("obs_password")));
        update = SettingsUpdate();
        update.requestId = 4;
        update.obsPort = 4455;
        QVERIFY(!settingsUpdateMessage(update).contains(QStringLiteral("obs_password")));
        QVERIFY(!parseSettingsUpdate(QJsonObject{{QStringLiteral("request_id"), 1},
                                                 {QStringLiteral("obs_enabled"), QStringLiteral("ja")}},
                                     &parsed, &error));
        QVERIFY(!parseSettingsUpdate(QJsonObject{{QStringLiteral("request_id"), 1},
                                                 {QStringLiteral("obs_password"), 5}},
                                     &parsed, &error));

        ObsStatusInfo status;
        ObsStatusInfo backStatus;
        QCOMPARE(QString::fromUtf8(encodeMessage(obsStatusMessage(status))),
                 QStringLiteral("{\"current_scene\":null,\"message\":null,\"obs_version\":null,\"scenes\":[],"
                                "\"type\":\"obs_status\",\"websocket_version\":null}\n"));
        status.message = QStringLiteral("OBS nicht erreichbar");
        QVERIFY2(parseObsStatus(obsStatusMessage(status), &backStatus, &error), qPrintable(error));
        QCOMPARE(backStatus, status);
        status = ObsStatusInfo();
        status.obsVersion = QStringLiteral("33.0.1");
        status.websocketVersion = QStringLiteral("5.7.6");
        status.currentScene = {QStringLiteral("a"), QStringLiteral("Live")};
        status.scenes = {{QStringLiteral("a"), QStringLiteral("Live")}, {QStringLiteral("b"), QStringLiteral("Pause")}};
        QVERIFY2(parseObsStatus(obsStatusMessage(status), &backStatus, &error), qPrintable(error));
        QCOMPARE(backStatus, status);
        QJsonObject bad = obsStatusMessage(status);
        bad.remove(QStringLiteral("scenes"));
        QVERIFY(!parseObsStatus(bad, &backStatus, &error));
        bad = obsStatusMessage(status);
        bad.insert(QStringLiteral("current_scene"), 3);
        QVERIFY(!parseObsStatus(bad, &backStatus, &error));
        bad = obsStatusMessage(status);
        bad.insert(QStringLiteral("message"), 3);
        QVERIFY(!parseObsStatus(bad, &backStatus, &error));
    }

    // P10c, E-29: Quellen in OBS, ohne URL und ohne Token
    void obsSourceMessages()
    {
        const QUuid a = QUuid::fromString(QStringLiteral("aaaaaaaa-0000-4000-8000-000000000001"));
        const QUuid b = QUuid::fromString(QStringLiteral("bbbbbbbb-0000-4000-8000-000000000002"));
        const QUuid c = QUuid::fromString(QStringLiteral("cccccccc-0000-4000-8000-000000000003"));
        const QList<ObsSourceInfo> sources = {{a, ObsSourceState::None, QString()},
                                              {b, ObsSourceState::Present, QStringLiteral("Quelle")},
                                              {c, ObsSourceState::Missing, QStringLiteral("Weg")}};
        QCOMPARE(QString::fromUtf8(encodeMessage(obsSourcesMessage({sources.at(1)}))),
                 QStringLiteral("{\"sources\":[{\"input_name\":\"Quelle\",\"overlay_id\":\"bbbbbbbb-0000-4000-8000-000000000002\","
                                "\"state\":\"present\"}],\"type\":\"obs_sources\"}\n"));
        QList<ObsSourceInfo> back;
        QString error;
        QVERIFY2(parseObsSources(obsSourcesMessage(sources), &back, &error), qPrintable(error));
        QCOMPARE(back, sources);
        QVERIFY(!parseObsSources(QJsonObject{}, &back, &error));
        QJsonObject bad = obsSourcesMessage(sources);
        QJsonArray list = bad.value(QStringLiteral("sources")).toArray();
        QJsonObject first = list.at(0).toObject();
        first.insert(QStringLiteral("state"), QStringLiteral("vielleicht"));
        list[0] = first;
        bad.insert(QStringLiteral("sources"), list);
        QVERIFY(!parseObsSources(bad, &back, &error));

        const ObsSourceRequest request{5, a, QStringLiteral("szene"), QStringLiteral("Name")};
        ObsSourceRequest parsed;
        QVERIFY2(parseObsCreateSource(obsCreateSourceMessage(request), &parsed, &error), qPrintable(error));
        QCOMPARE(parsed, request);
        QCOMPARE(messageType(obsCreateSourceMessage(request)), QStringLiteral("obs_create_source"));
        QJsonObject noName = obsCreateSourceMessage(request);
        noName.remove(QStringLiteral("name"));
        QVERIFY(!parseObsCreateSource(noName, &parsed, &error));
        QVERIFY2(parseObsAddToScene(obsAddToSceneMessage(request), &parsed, &error), qPrintable(error));
        QCOMPARE(parsed, (ObsSourceRequest{5, a, QStringLiteral("szene"), QString()}));
        QCOMPARE(messageType(obsAddToSceneMessage(request)), QStringLiteral("obs_add_to_scene"));
        QVERIFY(!obsAddToSceneMessage(request).contains(QStringLiteral("name")));
        QJsonObject noScene = obsAddToSceneMessage(request);
        noScene.remove(QStringLiteral("scene_uuid"));
        QVERIFY(!parseObsAddToScene(noScene, &parsed, &error));
    }

    // P13: twitch_status und die Anfragen zu den Konten
    void twitchMessages()
    {
        TwitchStatusInfo info;
        info.enabled = true;
        info.message = QStringLiteral("Rechte fehlen");
        info.live = true;
        info.subscriptions = {{QStringLiteral("channel.follow"), true, QString()},
                              {QStringLiteral("channel.raid"), false, QStringLiteral("HTTP 403")}};
        info.channel.state = QStringLiteral("ok");
        info.channel.login = QStringLiteral("testkanal");
        info.channel.userId = QStringLiteral("1");
        info.channel.missingScopes = {QStringLiteral("bits:read")};
        info.bot.state = QStringLiteral("off");
        info.bot.loginPending = TwitchLoginPending{QStringLiteral("ABCD1234"), QStringLiteral("https://www.twitch.tv/activate"),
                                                   QDateTime(QDate(2026, 11, 15), QTime(12, 0), QTimeZone::UTC)};
        info.badgeProblem = QStringLiteral("Abzeichen nicht aktiv: Bot nicht angemeldet.");
        const QJsonObject o = twitchStatusMessage(info);
        QCOMPARE(messageType(o), QStringLiteral("twitch_status"));
        TwitchStatusInfo back;
        QString error;
        QVERIFY2(parseTwitchStatus(o, &back, &error), qPrintable(error));
        QCOMPARE(back, info);
        QCOMPARE(o.value(QStringLiteral("accounts")).toObject().value(QStringLiteral("channel")).toObject()
                     .value(QStringLiteral("login_pending")), QJsonValue(QJsonValue::Null));
        QVERIFY2(parseTwitchStatus(twitchStatusMessage({}), &back, &error), qPrintable(error));
        QCOMPARE(back, TwitchStatusInfo());
        QJsonObject bad = o;
        QJsonObject accounts = bad.value(QStringLiteral("accounts")).toObject();
        QJsonObject channel = accounts.value(QStringLiteral("channel")).toObject();
        channel.insert(QStringLiteral("state"), QStringLiteral("gut"));
        accounts.insert(QStringLiteral("channel"), channel);
        bad.insert(QStringLiteral("accounts"), accounts);
        QVERIFY(!parseTwitchStatus(bad, &back, &error));

        const TwitchAccountRequest request{4, QStringLiteral("bot")};
        TwitchAccountRequest parsed;
        for (const char *type : {msg::kTwitchLoginStart, msg::kTwitchLoginCancel, msg::kTwitchLogout}) {
            const QJsonObject m = twitchAccountRequestMessage(type, request);
            QCOMPARE(messageType(m), QLatin1String(type));
            QVERIFY2(parseTwitchAccountRequest(m, &parsed, &error), qPrintable(error));
            QCOMPARE(parsed, request);
        }
        QVERIFY(!parseTwitchAccountRequest(twitchAccountRequestMessage(msg::kTwitchLogout, {4, QStringLiteral("kanal")}),
                                           &parsed, &error));
    }

    // P16 A12: youtube_status und youtube_login_*
    void youtubeMessages()
    {
        YouTubeStatusInfo info;
        info.enabled = true;
        info.accountState = QStringLiteral("ok");
        info.channelId = QStringLiteral("UCtest");
        info.channelTitle = QStringLiteral("Testkanal");
        info.loginPending = YouTubeLoginPending{QStringLiteral("http://127.0.0.1:1/o/oauth2/v2/auth?state=x"),
                                                QDateTime(QDate(2026, 12, 2), QTime(10, 5), QTimeZone::UTC)};
        info.chatState = QStringLiteral("live");
        info.broadcastTitle = QStringLiteral("Test-Stream");
        info.quotaUsed = 1240;
        info.quotaStopAt = 9500;
        info.quotaResetAt = QDateTime(QDate(2026, 12, 3), QTime(8, 0), QTimeZone::UTC);
        const QJsonObject o = youtubeStatusMessage(info);
        YouTubeStatusInfo back;
        QString error;
        QVERIFY2(parseYouTubeStatus(o, &back, &error), qPrintable(error));
        QCOMPARE(back, info);
        // Ohne YouTube im Kern: leere Felder als null
        YouTubeStatusInfo off;
        off.accountMessage = QStringLiteral("Kern ohne Anbindung an YouTube gebaut");
        QVERIFY2(parseYouTubeStatus(youtubeStatusMessage(off), &back, &error), qPrintable(error));
        QCOMPARE(back, off);
        QCOMPARE(youtubeStatusMessage(off).value(QStringLiteral("quota")).toObject().value(QStringLiteral("reset_at")),
                 QJsonValue(QJsonValue::Null));
        QJsonObject bad = o;
        bad.insert(QStringLiteral("chat"), QJsonObject{{QStringLiteral("state"), QStringLiteral("unbekannt")}});
        QVERIFY(!parseYouTubeStatus(bad, &back, &error));
        bad = o;
        QJsonObject account = bad.value(QStringLiteral("account")).toObject();
        account.insert(QStringLiteral("state"), QStringLiteral("nein"));
        bad.insert(QStringLiteral("account"), account);
        QVERIFY(!parseYouTubeStatus(bad, &back, &error));
        bad = o;
        bad.remove(QStringLiteral("quota"));
        QVERIFY(!parseYouTubeStatus(bad, &back, &error));

        qint64 id = 0;
        const QJsonObject request = youtubeRequestMessage(msg::kYouTubeLoginStart, 42);
        QCOMPARE(messageType(request), QStringLiteral("youtube_login_start"));
        QVERIFY2(parseYouTubeRequest(request, &id, &error), qPrintable(error));
        QCOMPARE(id, 42);
        QVERIFY(!parseYouTubeRequest(QJsonObject{{QStringLiteral("type"), QStringLiteral("youtube_logout")}}, &id, &error));
    }

    // P16 B6: color_vote hin und zurück, strenges Lesen, Anfragen color_vote_reset und color_rewards_create
    void colorVoteMessages()
    {
        ColorVoteInfo info;
        info.hue = 145.5;
        info.fromHue = 25;
        info.transitionMs = 4000;
        info.elapsedMs = 1200;
        info.halfLifeMinutes = 30;
        info.cost = 250;
        for (VoteColor color : kVoteColors) {
            info.points.insert(voteColorKey(color), color == VoteColor::Green ? 250 : 0);
            info.rewards.insert(voteColorKey(color), {QString::fromLatin1(kRewardCreated), QString()});
        }
        info.rewards.insert(QStringLiteral("green"), {QString::fromLatin1(kRewardError), QStringLiteral("Twitch antwortet mit 400")});
        const QJsonObject o = colorVoteMessage(info);
        QCOMPARE(messageType(o), QLatin1String(msg::kColorVote));
        ColorVoteInfo back;
        QString error;
        QVERIFY2(parseColorVoteMessage(o, &back, &error), qPrintable(error));
        QCOMPARE(back, info);
        // ohne Stimme: hue null
        info.hue.reset();
        QVERIFY2(parseColorVoteMessage(colorVoteMessage(info), &back, &error), qPrintable(error));
        QVERIFY(!back.hue.has_value());
        // streng: Farbe fehlt, Zustand unbekannt, Farbton ausserhalb
        QJsonObject wrong = o;
        QJsonObject points = wrong.value(QStringLiteral("points")).toObject();
        points.remove(QStringLiteral("violet"));
        wrong.insert(QStringLiteral("points"), points);
        QVERIFY(!parseColorVoteMessage(wrong, &back, &error));
        wrong = o;
        wrong.insert(QStringLiteral("rewards"), QJsonObject{{QStringLiteral("red"), QJsonObject{{QStringLiteral("state"), QStringLiteral("gross")}}}});
        QVERIFY(!parseColorVoteMessage(wrong, &back, &error));
        wrong = o;
        wrong.insert(QStringLiteral("hue"), 360);
        QVERIFY(!parseColorVoteMessage(wrong, &back, &error));
        for (const char *type : {msg::kColorVoteReset, msg::kColorRewardsCreate}) {
            const QJsonObject r = colorVoteRequestMessage(type, 7);
            QCOMPARE(messageType(r), QLatin1String(type));
            qint64 id = 0;
            QVERIFY(parseColorVoteRequest(r, &id, &error));
            QCOMPARE(id, 7);
        }
        // update_settings mit den Feldern der Farbwahl
        SettingsUpdate update;
        update.requestId = 3;
        update.colorVoteCost = 500;
        update.colorVoteHalfLifeMinutes = 60;
        SettingsUpdate parsed;
        QVERIFY2(parseSettingsUpdate(settingsUpdateMessage(update), &parsed, &error), qPrintable(error));
        QCOMPARE(parsed, update);
    }

    // P17 B1 (Version 24): color_vote mit Modus und Anker, Durchlauf in update_settings und settings
    void colorVoteCycle()
    {
        ColorVoteInfo info;
        info.hue = 145;
        info.fromHue = 25;
        info.transitionMs = 4000;
        for (VoteColor color : kVoteColors) {
            info.points.insert(voteColorKey(color), 0);
            info.rewards.insert(voteColorKey(color), {QString::fromLatin1(kRewardMissing), QString()});
        }
        info.cycleMs = 300000;
        info.clockMs = 123456;
        // «Kanalpunkte»: anchor_* null
        QJsonObject o = colorVoteMessage(info);
        QCOMPARE(o.value(QStringLiteral("mode")).toString(), QStringLiteral("points"));
        QVERIFY(o.value(QStringLiteral("anchor_hue")).isNull());
        QVERIFY(o.value(QStringLiteral("anchor_elapsed_ms")).isNull());
        QCOMPARE(o.value(QStringLiteral("rewards_paused")).toBool(true), false);
        ColorVoteInfo back;
        QString error;
        QVERIFY2(parseColorVoteMessage(o, &back, &error), qPrintable(error));
        QCOMPARE(back, info);
        // «Automatisch»
        info.mode = ReglerMode::Auto;
        info.anchorHue = 359.5;
        info.anchorElapsedMs = 2500;
        info.rewardsPaused = true;
        o = colorVoteMessage(info);
        QCOMPARE(o.value(QStringLiteral("mode")).toString(), QStringLiteral("auto"));
        QVERIFY2(parseColorVoteMessage(o, &back, &error), qPrintable(error));
        QCOMPARE(back, info);
        // streng: Modus unbekannt, Anker fehlt bei auto, Anker bei points, Felder fehlen
        const auto rejected = [&](const QJsonObject &m) { return !parseColorVoteMessage(m, &back, &error); };
        QJsonObject wrong = o;
        wrong.insert(QStringLiteral("mode"), QStringLiteral("random"));
        QVERIFY(rejected(wrong));
        wrong = o;
        wrong.insert(QStringLiteral("anchor_hue"), QJsonValue::Null);
        QVERIFY(rejected(wrong));
        wrong.insert(QStringLiteral("anchor_hue"), 360);
        QVERIFY(rejected(wrong));
        wrong = o;
        wrong.insert(QStringLiteral("anchor_elapsed_ms"), QJsonValue::Null);
        QVERIFY(rejected(wrong));
        wrong = o;
        wrong.insert(QStringLiteral("mode"), QStringLiteral("points"));
        QVERIFY(rejected(wrong));
        for (const char *key : {"mode", "cycle_ms", "clock_ms", "rewards_paused", "anchor_hue"}) {
            wrong = o;
            wrong.remove(QLatin1String(key));
            QVERIFY2(rejected(wrong), key);
        }
        // update_settings: Modus streng, Runde als Zahl (Bereich prüft der Kern)
        SettingsUpdate update;
        update.requestId = 4;
        update.colorMode = ReglerMode::Auto;
        update.colorCycleMinutes = 7;
        SettingsUpdate parsed;
        QVERIFY2(parseSettingsUpdate(settingsUpdateMessage(update), &parsed, &error), qPrintable(error));
        QCOMPARE(parsed, update);
        update.colorMode.reset();
        QVERIFY2(parseSettingsUpdate(settingsUpdateMessage(update), &parsed, &error), qPrintable(error));
        QCOMPARE(parsed, update); // nur die Runde (Teiländerung)
        QJsonObject u = settingsUpdateMessage(update);
        u.insert(QStringLiteral("color_mode"), QStringLiteral("automatisch"));
        QVERIFY(!parseSettingsUpdate(u, &parsed, &error));
        u.insert(QStringLiteral("color_mode"), 1);
        QVERIFY(!parseSettingsUpdate(u, &parsed, &error));
        // settings: Modus und Runde hin und zurück, Runde ausserhalb abgewiesen
        SettingsInfo settings{{8081, QString()}, 1024, 32767, QStringLiteral("/tmp/kern.ini"), QString()};
        settings.settings.colorMode = ReglerMode::Auto;
        settings.settings.colorCycleMinutes = 10;
        SettingsInfo settingsBack;
        QVERIFY2(parseSettings(settingsMessage(settings), &settingsBack, &error), qPrintable(error));
        QCOMPARE(settingsBack.settings.colorMode, ReglerMode::Auto);
        QCOMPARE(settingsBack.settings.colorCycleMinutes, 10);
        QJsonObject s = settingsMessage(settings);
        s.insert(QStringLiteral("color_cycle_min"), 11);
        QVERIFY(!parseSettings(s, &settingsBack, &error));
        s = settingsMessage(settings);
        s.remove(QStringLiteral("color_mode"));
        QVERIFY(!parseSettings(s, &settingsBack, &error));
    }

    // P17b-1 (Version 25): Modus «Fest» in color_vote, update_settings und settings
    void colorVoteFixed()
    {
        ColorVoteInfo info;
        info.hue = 145;
        info.fromHue = 25;
        info.transitionMs = 4000;
        for (VoteColor color : kVoteColors) {
            info.points.insert(voteColorKey(color), 0);
            info.rewards.insert(voteColorKey(color), {QString::fromLatin1(kRewardMissing), QString()});
        }
        info.cycleMs = 300000;
        info.clockMs = 123456;
        // «Kanalpunkte»: P17b-3 (Version 26) fixed_* auch hier, Standard 195
        QJsonObject o = colorVoteMessage(info);
        QCOMPARE(o.value(QStringLiteral("fixed_hue")).toDouble(), 195.0);
        QCOMPARE(o.value(QStringLiteral("fixed_from_hue")).toDouble(), 195.0);
        QCOMPARE(o.value(QStringLiteral("fixed_elapsed_ms")).toDouble(), 0.0);
        // «Fest»: hin und zurück
        info.mode = ReglerMode::Fixed;
        info.fixedHue = 359.5;
        info.fixedFromHue = 12.5;
        info.fixedElapsedMs = 1500;
        info.rewardsPaused = true;
        o = colorVoteMessage(info);
        QCOMPARE(o.value(QStringLiteral("mode")).toString(), QStringLiteral("fixed"));
        QCOMPARE(o.value(QStringLiteral("fixed_hue")).toDouble(), 359.5);
        QCOMPARE(o.value(QStringLiteral("fixed_from_hue")).toDouble(), 12.5);
        QCOMPARE(o.value(QStringLiteral("fixed_elapsed_ms")).toDouble(), 1500.0);
        QVERIFY(o.value(QStringLiteral("anchor_hue")).isNull());
        ColorVoteInfo back;
        QString error;
        QVERIFY2(parseColorVoteMessage(o, &back, &error), qPrintable(error));
        QCOMPARE(back, info);
        // streng: fixed_* fehlen, null oder ausserhalb (in jedem Modus, P17b-3), Anker bei fixed
        const auto rejected = [&](const QJsonObject &m) { return !parseColorVoteMessage(m, &back, &error); };
        for (const char *mode : {"fixed", "points"}) {
            QJsonObject base = o;
            base.insert(QStringLiteral("mode"), QLatin1String(mode));
            QVERIFY2(!rejected(base), mode);
            for (const char *key : {"fixed_hue", "fixed_from_hue", "fixed_elapsed_ms"}) {
                QJsonObject wrong = base;
                wrong.insert(QLatin1String(key), QJsonValue::Null);
                QVERIFY2(rejected(wrong), key);
                wrong.remove(QLatin1String(key));
                QVERIFY2(rejected(wrong), key);
            }
        }
        QJsonObject wrong = o;
        wrong.insert(QStringLiteral("fixed_hue"), 360);
        QVERIFY(rejected(wrong));
        wrong = o;
        wrong.insert(QStringLiteral("fixed_from_hue"), -1);
        QVERIFY(rejected(wrong));
        wrong = o;
        wrong.insert(QStringLiteral("anchor_hue"), 10);
        wrong.insert(QStringLiteral("anchor_elapsed_ms"), 10);
        QVERIFY(rejected(wrong));
        // update_settings: "fixed" und color_fixed_hue (Bereich prüft der Kern)
        SettingsUpdate update;
        update.requestId = 5;
        update.colorMode = ReglerMode::Fixed;
        update.colorFixedHue = 42.5;
        SettingsUpdate parsed;
        QVERIFY2(parseSettingsUpdate(settingsUpdateMessage(update), &parsed, &error), qPrintable(error));
        QCOMPARE(parsed, update);
        QCOMPARE(settingsUpdateMessage(update).value(QStringLiteral("color_mode")).toString(), QStringLiteral("fixed"));
        update.colorMode.reset();
        QVERIFY2(parseSettingsUpdate(settingsUpdateMessage(update), &parsed, &error), qPrintable(error));
        QCOMPARE(parsed, update); // nur der Farbton (Teiländerung)
        QJsonObject u = settingsUpdateMessage(update);
        u.insert(QStringLiteral("color_fixed_hue"), QStringLiteral("42.5"));
        QVERIFY(!parseSettingsUpdate(u, &parsed, &error));
        u.insert(QStringLiteral("color_mode"), QStringLiteral("fest"));
        u.insert(QStringLiteral("color_fixed_hue"), 42.5);
        QVERIFY(!parseSettingsUpdate(u, &parsed, &error));
        // settings: Modus und Farbton hin und zurück, ungültiger Farbton abgewiesen
        SettingsInfo settings{{8081, QString()}, 1024, 32767, QStringLiteral("/tmp/kern.ini"), QString()};
        settings.settings.colorMode = ReglerMode::Fixed;
        settings.settings.colorFixedHue = 0.5;
        SettingsInfo settingsBack;
        QVERIFY2(parseSettings(settingsMessage(settings), &settingsBack, &error), qPrintable(error));
        QCOMPARE(settingsBack.settings.colorMode, ReglerMode::Fixed);
        QCOMPARE(settingsBack.settings.colorFixedHue, 0.5);
        for (const QJsonValue &bad : {QJsonValue(360), QJsonValue(12.25), QJsonValue(-0.5), QJsonValue(QJsonValue::Null)}) {
            QJsonObject s = settingsMessage(settings);
            s.insert(QStringLiteral("color_fixed_hue"), bad);
            QVERIFY(!parseSettings(s, &settingsBack, &error));
        }
        QJsonObject s = settingsMessage(settings);
        s.remove(QStringLiteral("color_fixed_hue"));
        QVERIFY(!parseSettings(s, &settingsBack, &error));
    }

    // P10-vor: Einstellungen des Kerns
    void settingsMessages()
    {
        const SettingsInfo info{{8081, QStringLiteral("192.0.2.20")}, 1024, 32767,
                                QStringLiteral("/tmp/kern.ini"), QString()};
        const QJsonObject o = settingsMessage(info);
        QCOMPARE(QString::fromUtf8(encodeMessage(o)),
                 QStringLiteral("{\"camera_enabled\":false,\"camera_host\":\"\",\"camera_port\":8093," // P15 d2
                                "\"color_cycle_min\":5,\"color_fixed_hue\":195,\"color_mode\":\"points\"," // P17 B1, P17b-1
                                "\"color_vote_cost\":250,\"color_vote_half_life_min\":30," // P16 B6
                                "\"file\":\"/tmp/kern.ini\",\"home_address\":\"192.0.2.20\","
                                "\"obs_enabled\":false,\"obs_host\":\"\",\"obs_password_set\":false,"
                                "\"obs_port\":4455,\"port\":8081,"
                                "\"port_max\":32767,\"port_min\":1024,\"settings_error\":null,"
                                // P13
                                "\"twitch_client_id\":\"\",\"twitch_client_secret_set\":false,\"twitch_enabled\":false,"
                                "\"type\":\"settings\","
                                // P16 A12
                                "\"youtube_client_id\":\"\",\"youtube_client_secret_set\":false,"
                                "\"youtube_enabled\":false,\"youtube_quota\":10000,\"youtube_quota_max\":1000000,"
                                "\"youtube_quota_min\":100}\n")
                     .insert(1, QStringLiteral("\"audio_offset_max_ms\":500,\"audio_offset_min_ms\":-500,"
                                               "\"audio_routes\":{\"aktionen\":{\"offset_ms\":0,\"output\":\"\"},"
                                               "\"video\":{\"offset_ms\":0,\"output\":\"\"}},")));
        SettingsInfo back;
        QString error;
        QVERIFY2(parseSettings(o, &back, &error), qPrintable(error));
        QCOMPARE(back, info);
        QJsonObject bad = o;
        bad.insert(QStringLiteral("settings_error"), 3);
        QVERIFY(!parseSettings(bad, &back, &error));
        bad = o;
        bad.remove(QStringLiteral("home_address"));
        QVERIFY(!parseSettings(bad, &back, &error));

        // P12b b3: Ausgang und Versatz je Zweck, Bereich des Versatzes
        SettingsInfo audio = info;
        audio.settings.audioRoutes[QStringLiteral("video")] = {QStringLiteral("test_ausgang"), -120};
        QVERIFY2(parseSettings(settingsMessage(audio), &back, &error), qPrintable(error));
        QCOMPARE(back, audio);
        QCOMPARE(settingsMessage(audio).value(QStringLiteral("audio_routes")).toObject(),
                 (QJsonObject{{QStringLiteral("aktionen"), QJsonObject{{QStringLiteral("output"), QString()},
                                                                       {QStringLiteral("offset_ms"), 0}}},
                              {QStringLiteral("video"), QJsonObject{{QStringLiteral("output"), QStringLiteral("test_ausgang")},
                                                                    {QStringLiteral("offset_ms"), -120}}}}));
        for (const QString &field : {QStringLiteral("audio_routes"), QStringLiteral("audio_offset_min_ms"),
                                     QStringLiteral("audio_offset_max_ms")}) {
            bad = o;
            bad.remove(field);
            QVERIFY2(!parseSettings(bad, &back, &error), qPrintable(field));
            QVERIFY2(error.contains(field), qPrintable(error));
        }
        bad = o;
        bad.insert(QStringLiteral("audio_offset_min_ms"), 501);
        QVERIFY(!parseSettings(bad, &back, &error));
        bad = o;
        bad.insert(QStringLiteral("audio_routes"), QJsonObject{{QStringLiteral("video"), 3}});
        QVERIFY(!parseSettings(bad, &back, &error));
        bad.insert(QStringLiteral("audio_routes"),
                   QJsonObject{{QStringLiteral("video"), QJsonObject{{QStringLiteral("output"), QStringLiteral("a")}}}});
        QVERIFY(!parseSettings(bad, &back, &error)); // offset_ms fehlt
        bad.insert(QStringLiteral("audio_routes"),
                   QJsonObject{{QStringLiteral("video"), QJsonObject{{QStringLiteral("output"), 1},
                                                                     {QStringLiteral("offset_ms"), 0}}}});
        QVERIFY(!parseSettings(bad, &back, &error));

        // P13: Twitch; das Secret geht nur hinein, zurück kommt «gesetzt»
        SettingsInfo twitch = info;
        twitch.settings.twitchEnabled = true;
        twitch.settings.twitchClientId = QStringLiteral("testclient");
        twitch.twitchClientSecretSet = true;
        QVERIFY2(parseSettings(settingsMessage(twitch), &back, &error), qPrintable(error));
        QCOMPARE(back, twitch);
        for (const QString &field : {QStringLiteral("twitch_enabled"), QStringLiteral("twitch_client_id"),
                                     QStringLiteral("twitch_client_secret_set")}) {
            bad = o;
            bad.remove(field);
            QVERIFY2(!parseSettings(bad, &back, &error), qPrintable(field));
        }
        SettingsUpdate twitchUpdate;
        twitchUpdate.requestId = 8;
        twitchUpdate.twitchEnabled = false;
        twitchUpdate.twitchClientId = QStringLiteral("abc");
        twitchUpdate.twitchClientSecret = QString();
        SettingsUpdate twitchParsed;
        QVERIFY2(parseSettingsUpdate(settingsUpdateMessage(twitchUpdate), &twitchParsed, &error), qPrintable(error));
        QCOMPARE(twitchParsed, twitchUpdate);
        twitchUpdate.twitchEnabled.reset();
        twitchUpdate.twitchClientId.reset();
        QVERIFY2(parseSettingsUpdate(settingsUpdateMessage(twitchUpdate), &twitchParsed, &error), qPrintable(error));
        QCOMPARE(twitchParsed, twitchUpdate);

        // P15 d2: Kamera-Dienst
        SettingsInfo camera = info;
        camera.settings.cameraEnabled = true;
        camera.settings.cameraHost = QStringLiteral("192.0.2.30");
        camera.settings.cameraPort = 9000;
        QVERIFY2(parseSettings(settingsMessage(camera), &back, &error), qPrintable(error));
        QCOMPARE(back, camera);
        for (const QString &field : {QStringLiteral("camera_enabled"), QStringLiteral("camera_host"),
                                     QStringLiteral("camera_port")}) {
            bad = o;
            bad.remove(field);
            QVERIFY2(!parseSettings(bad, &back, &error), qPrintable(field));
        }
        SettingsUpdate cameraUpdate;
        cameraUpdate.requestId = 9;
        cameraUpdate.cameraEnabled = true;
        cameraUpdate.cameraHost = QStringLiteral("192.0.2.30");
        cameraUpdate.cameraPort = 8093;
        SettingsUpdate cameraParsed;
        QVERIFY2(parseSettingsUpdate(settingsUpdateMessage(cameraUpdate), &cameraParsed, &error), qPrintable(error));
        QCOMPARE(cameraParsed, cameraUpdate);
        cameraUpdate.cameraEnabled.reset();
        cameraUpdate.cameraHost.reset();
        QVERIFY2(parseSettingsUpdate(settingsUpdateMessage(cameraUpdate), &cameraParsed, &error), qPrintable(error));
        QCOMPARE(cameraParsed, cameraUpdate);
        QJsonObject badUpdate = settingsUpdateMessage(cameraUpdate);
        badUpdate.insert(QStringLiteral("camera_port"), QStringLiteral("8093"));
        QVERIFY(!parseSettingsUpdate(badUpdate, &cameraParsed, &error));

        // P16 A12: YouTube; das Secret geht nur hinein, zurück kommt «gesetzt»
        SettingsInfo youtube = info;
        youtube.settings.youtubeEnabled = true;
        youtube.settings.youtubeClientId = QStringLiteral("123-abc.apps.googleusercontent.com");
        youtube.settings.youtubeQuota = 20000;
        youtube.youtubeClientSecretSet = true;
        QVERIFY2(parseSettings(settingsMessage(youtube), &back, &error), qPrintable(error));
        QCOMPARE(back, youtube);
        for (const QString &field :
             {QStringLiteral("youtube_enabled"), QStringLiteral("youtube_client_id"), QStringLiteral("youtube_client_secret_set"),
              QStringLiteral("youtube_quota"), QStringLiteral("youtube_quota_min"), QStringLiteral("youtube_quota_max")}) {
            bad = o;
            bad.remove(field);
            QVERIFY2(!parseSettings(bad, &back, &error), qPrintable(field));
        }
        bad = o;
        bad.insert(QStringLiteral("youtube_quota_min"), 2000000);
        QVERIFY(!parseSettings(bad, &back, &error));
        SettingsUpdate youtubeUpdate;
        youtubeUpdate.requestId = 10;
        youtubeUpdate.youtubeEnabled = true;
        youtubeUpdate.youtubeClientId = QStringLiteral("abc.apps.googleusercontent.com");
        youtubeUpdate.youtubeClientSecret = QStringLiteral("geheim");
        youtubeUpdate.youtubeQuota = 5000;
        SettingsUpdate youtubeParsed;
        QVERIFY2(parseSettingsUpdate(settingsUpdateMessage(youtubeUpdate), &youtubeParsed, &error), qPrintable(error));
        QCOMPARE(youtubeParsed, youtubeUpdate);
        youtubeUpdate = SettingsUpdate();
        youtubeUpdate.requestId = 11;
        youtubeUpdate.youtubeClientSecret = QString(); // löschen
        QVERIFY2(parseSettingsUpdate(settingsUpdateMessage(youtubeUpdate), &youtubeParsed, &error), qPrintable(error));
        QCOMPARE(youtubeParsed, youtubeUpdate);
        badUpdate = settingsUpdateMessage(youtubeUpdate);
        badUpdate.insert(QStringLiteral("youtube_quota"), QStringLiteral("5000"));
        QVERIFY(!parseSettingsUpdate(badUpdate, &youtubeParsed, &error));

        SettingsUpdate update;
        update.requestId = 7;
        update.port = 8090;
        QCOMPARE(QString::fromUtf8(encodeMessage(settingsUpdateMessage(update))),
                 QStringLiteral("{\"port\":8090,\"request_id\":7,\"type\":\"update_settings\"}\n"));
        SettingsUpdate parsed;
        QVERIFY2(parseSettingsUpdate(settingsUpdateMessage(update), &parsed, &error), qPrintable(error));
        QCOMPARE(parsed, update);
        update.port.reset();
        update.homeAddress = QString();
        QVERIFY(parseSettingsUpdate(settingsUpdateMessage(update), &parsed, &error));
        QCOMPARE(parsed.homeAddress, std::optional<QString>(QString()));
        // ohne Wert, Port keine ganze Zahl
        QVERIFY(!parseSettingsUpdate(QJsonObject{{QStringLiteral("type"), QStringLiteral("update_settings")},
                                                 {QStringLiteral("request_id"), 1}},
                                     &parsed, &error));
        QVERIFY(!parseSettingsUpdate(QJsonObject{{QStringLiteral("request_id"), 1},
                                                 {QStringLiteral("port"), 80.5}},
                                     &parsed, &error));
        QVERIFY(!parseSettingsUpdate(QJsonObject{{QStringLiteral("request_id"), 1},
                                                 {QStringLiteral("home_address"), 1}},
                                     &parsed, &error));
        // Bereich prüft erst der Kern
        QVERIFY(parseSettingsUpdate(QJsonObject{{QStringLiteral("request_id"), 1},
                                                {QStringLiteral("port"), 80}},
                                    &parsed, &error));

        // P12b b3: audio_routes, je Zweck output und/oder offset_ms
        SettingsUpdate audioUpdate;
        audioUpdate.requestId = 8;
        audioUpdate.audioRoutes.insert(QStringLiteral("video"), AudioRouteChange{QStringLiteral("test_ausgang"), std::nullopt});
        QCOMPARE(QString::fromUtf8(encodeMessage(settingsUpdateMessage(audioUpdate))),
                 QStringLiteral("{\"audio_routes\":{\"video\":{\"output\":\"test_ausgang\"}},\"request_id\":8,"
                                "\"type\":\"update_settings\"}\n"));
        QVERIFY2(parseSettingsUpdate(settingsUpdateMessage(audioUpdate), &parsed, &error), qPrintable(error));
        QCOMPARE(parsed, audioUpdate);
        audioUpdate.audioRoutes[QStringLiteral("video")] = AudioRouteChange{std::nullopt, -500};
        QVERIFY2(parseSettingsUpdate(settingsUpdateMessage(audioUpdate), &parsed, &error), qPrintable(error));
        QCOMPARE(parsed, audioUpdate);
        audioUpdate.audioRoutes[QStringLiteral("video")] = AudioRouteChange{QString(), 0};
        audioUpdate.port = 9000;
        QVERIFY2(parseSettingsUpdate(settingsUpdateMessage(audioUpdate), &parsed, &error), qPrintable(error));
        QCOMPARE(parsed, audioUpdate);
        // Unbekannte Zwecke und Bereich prüft erst der Kern
        QVERIFY(parseSettingsUpdate(QJsonObject{{QStringLiteral("request_id"), 1},
                                                {QStringLiteral("audio_routes"),
                                                 QJsonObject{{QStringLiteral("musik"),
                                                              QJsonObject{{QStringLiteral("offset_ms"), 9999}}}}}},
                                    &parsed, &error));
        const QList<QJsonValue> badRoutes = {
            QJsonValue(3),
            QJsonValue(QJsonObject()), // leer
            QJsonObject{{QStringLiteral("video"), 3}},
            QJsonObject{{QStringLiteral("video"), QJsonObject()}}, // ohne output und offset_ms
            QJsonObject{{QStringLiteral("video"), QJsonObject{{QStringLiteral("output"), 1}}}},
            QJsonObject{{QStringLiteral("video"), QJsonObject{{QStringLiteral("offset_ms"), 1.5}}}},
            QJsonObject{{QStringLiteral("video"), QJsonObject{{QStringLiteral("offset_ms"), QStringLiteral("1")}}}},
        };
        for (const QJsonValue &routes : badRoutes) {
            QVERIFY2(!parseSettingsUpdate(QJsonObject{{QStringLiteral("request_id"), 1},
                                                      {QStringLiteral("audio_routes"), routes}},
                                          &parsed, &error),
                     QJsonDocument(QJsonObject{{QStringLiteral("r"), routes}}).toJson(QJsonDocument::Compact).constData());
        }
    }

    // P12b b3: Ausgänge für den Ton und Zustand je Zweck
    void audioOutputsMessages()
    {
        AudioOutputsInfo info;
        info.enabled = true;
        info.devices = {{QStringLiteral("test_ausgang.analog-stereo"), QStringLiteral("Testausgang"), true},
                        {QStringLiteral("test_pult"), QStringLiteral("Pult für Tests"), false}};
        info.routes.insert(QStringLiteral("video"), {QStringLiteral("missing"), QString()});
        const QJsonObject o = audioOutputsMessage(info);
        QCOMPARE(QString::fromUtf8(encodeMessage(o)),
                 QStringLiteral("{\"devices\":[{\"default\":true,\"description\":\"Testausgang\","
                                "\"name\":\"test_ausgang.analog-stereo\"},{\"default\":false,"
                                "\"description\":\"Pult für Tests\",\"name\":\"test_pult\"}],\"enabled\":true,"
                                "\"routes\":{\"video\":{\"detail\":null,\"state\":\"missing\"}},"
                                "\"type\":\"audio_outputs\"}\n"));
        AudioOutputsInfo back;
        QString error;
        QVERIFY2(parseAudioOutputs(o, &back, &error), qPrintable(error));
        QCOMPARE(back, info);
        // Jeder Zustand hin und zurück, mit Grund
        QCOMPARE(audioRouteStates(), (QStringList{QStringLiteral("no_pipewire"), QStringLiteral("no_target"),
                                                  QStringLiteral("missing"), QStringLiteral("connecting"),
                                                  QStringLiteral("playing"), QStringLiteral("error")}));
        for (const QString &state : audioRouteStates()) {
            info.routes[QStringLiteral("video")] = {state, QStringLiteral("Grund %1").arg(state)};
            QVERIFY2(parseAudioOutputs(audioOutputsMessage(info), &back, &error), qPrintable(error));
            QCOMPARE(back, info);
        }
        // Kern ohne Ton (DSS_CORE_AUDIO aus)
        QCOMPARE(QString::fromUtf8(encodeMessage(audioOutputsMessage({}))),
                 QStringLiteral("{\"devices\":[],\"enabled\":false,\"routes\":{},\"type\":\"audio_outputs\"}\n"));
        QVERIFY(parseAudioOutputs(audioOutputsMessage({}), &back, &error));
        QCOMPARE(back, AudioOutputsInfo());

        const auto rejected = [&](const char *field, const QJsonValue &value) {
            QJsonObject bad = o;
            bad.insert(QLatin1String(field), value);
            return !parseAudioOutputs(bad, &back, &error);
        };
        QVERIFY(rejected("enabled", 1));
        QVERIFY(rejected("devices", QJsonObject()));
        QVERIFY(rejected("devices", QJsonArray{3}));
        QVERIFY(rejected("devices", QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("a")},
                                                           {QStringLiteral("description"), QStringLiteral("b")}}}));
        QVERIFY(rejected("routes", QJsonArray()));
        QVERIFY(rejected("routes", QJsonObject{{QStringLiteral("video"), QJsonObject{{QStringLiteral("state"),
                                                                                     QStringLiteral("laut")},
                                                                                    {QStringLiteral("detail"), QJsonValue::Null}}}}));
        QVERIFY(error.contains(QStringLiteral("laut")));
        QVERIFY(rejected("routes", QJsonObject{{QStringLiteral("video"), QJsonObject{{QStringLiteral("state"),
                                                                                     QStringLiteral("playing")}}}}));
        QVERIFY(rejected("routes", QJsonObject{{QStringLiteral("video"), QJsonObject{{QStringLiteral("state"),
                                                                                     QStringLiteral("playing")},
                                                                                    {QStringLiteral("detail"), 1}}}}));
        QVERIFY(rejected("routes", QJsonObject{{QStringLiteral("video"), 1}}));
        QJsonObject missing = o;
        missing.remove(QStringLiteral("routes"));
        QVERIFY(!parseAudioOutputs(missing, &back, &error));
    }

    // P10: Adresse der Browserquelle
    void browserSourceMessages()
    {
        QCOMPARE(browserSourceUrl(QStringLiteral("192.0.2.20"), 8081, QStringLiteral("ueberblick"),
                                  QStringLiteral("abc")),
                 QStringLiteral("http://192.0.2.20:8081/o/ueberblick/abc/"));
        QCOMPARE(browserSourceLogPath(QStringLiteral("ueberblick")), QStringLiteral("/o/ueberblick/…"));

        const QUuid id = QUuid::fromString(QStringLiteral("2b0b3c39-4d0c-4c39-9a0e-6f1f0a3c1d11"));
        const BrowserSourceInfo info{id, QStringLiteral("http://192.0.2.20:8081/o/a/b/"), QString()};
        QJsonObject o = browserSourceMessage(info);
        QCOMPARE(QString::fromUtf8(encodeMessage(o)),
                 QStringLiteral("{\"overlay_id\":\"2b0b3c39-4d0c-4c39-9a0e-6f1f0a3c1d11\",\"problem\":null,"
                                "\"type\":\"browser_source\",\"url\":\"http://192.0.2.20:8081/o/a/b/\"}\n"));
        BrowserSourceInfo back;
        QString error;
        QVERIFY2(parseBrowserSource(o, &back, &error), qPrintable(error));
        QCOMPARE(back, info);
        const BrowserSourceInfo problem{id, QString(), QStringLiteral("Keine Adresse")};
        QVERIFY(parseBrowserSource(browserSourceMessage(problem), &back, &error));
        QCOMPARE(back, problem);
        // genau eines von url und problem
        o.insert(QStringLiteral("problem"), QStringLiteral("x"));
        QVERIFY(!parseBrowserSource(o, &back, &error));
        o.insert(QStringLiteral("url"), QJsonValue::Null);
        o.insert(QStringLiteral("problem"), QJsonValue::Null);
        QVERIFY(!parseBrowserSource(o, &back, &error));
        o.remove(QStringLiteral("problem"));
        QVERIFY(!parseBrowserSource(o, &back, &error));

        QUuid parsed;
        QVERIFY(parseGetBrowserSource(getBrowserSourceMessage(id), &parsed, &error));
        QCOMPARE(parsed, id);
        QCOMPARE(QString::fromUtf8(encodeMessage(getBrowserSourceMessage(QUuid()))),
                 QStringLiteral("{\"overlay_id\":null,\"type\":\"get_browser_source\"}\n"));
        QVERIFY(parseGetBrowserSource(getBrowserSourceMessage(QUuid()), &parsed, &error));
        QVERIFY(parsed.isNull());
        QVERIFY(!parseGetBrowserSource(simpleMessage(msg::kGetBrowserSource), &parsed, &error));
    }

    // P13: Ereignisfluss (subscribe_events, event_history, event, events_dropped)
    void eventMessages()
    {
        const SubscribeEvents request{{QStringLiteral("twitch."), QStringLiteral("obs.scene_changed")}, true};
        QJsonObject o = roundTrip(subscribeEventsMessage(request));
        QCOMPARE(messageType(o), QStringLiteral("subscribe_events"));
        SubscribeEvents backRequest;
        QString error;
        QVERIFY2(parseSubscribeEvents(o, &backRequest, &error), qPrintable(error));
        QCOMPARE(backRequest, request);
        // Leer = abbestellen
        QVERIFY(parseSubscribeEvents(subscribeEventsMessage({}), &backRequest, &error));
        QCOMPARE(backRequest, SubscribeEvents());
        // Filter gegen die Typenliste
        for (const QString &bad : {QStringLiteral("twitch"), QStringLiteral("twitch.gibtsnicht"),
                                   QStringLiteral("discord."), QString()}) { // youtube. gibt es seit P16 A11
            QVERIFY2(!parseSubscribeEvents(subscribeEventsMessage({{bad}, false}), &backRequest, &error),
                     qPrintable(bad));
        }
        QVERIFY(error.contains(QStringLiteral("Unbekannter Ereignistyp")));
        o.remove(QStringLiteral("history"));
        QVERIFY(!parseSubscribeEvents(o, &backRequest, &error));
        o = subscribeEventsMessage(request);
        o.insert(QStringLiteral("types"), QJsonArray{1});
        QVERIFY(!parseSubscribeEvents(o, &backRequest, &error));

        events::Event event;
        event.id = QUuid::fromString(QStringLiteral("3f1c2a4e-5b6d-4e7f-8a9b-0c1d2e3f4a5b"));
        event.type = QStringLiteral("obs.scene_changed");
        event.origin = QStringLiteral("obs");
        event.time = QDateTime(QDate(2026, 11, 15), QTime(14, 3, 7, 125), QTimeZone::UTC);
        event.data = QJsonObject{{QStringLiteral("scene_uuid"), QStringLiteral("u-1")},
                                 {QStringLiteral("scene_name"), QStringLiteral("Szene «test 2»")}};
        o = roundTrip(eventMessage(event));
        QCOMPARE(messageType(o), QStringLiteral("event"));
        QCOMPARE(QJsonDocument(o.value(QStringLiteral("event")).toObject()).toJson(QJsonDocument::Compact),
                 QByteArray("{\"data\":{\"scene_name\":\"Szene «test 2»\",\"scene_uuid\":\"u-1\"},"
                            "\"id\":\"3f1c2a4e-5b6d-4e7f-8a9b-0c1d2e3f4a5b\",\"origin\":\"obs\","
                            "\"origin_id\":\"\",\"time\":\"2026-11-15T14:03:07.125Z\",\"type\":\"obs.scene_changed\"}"));
        events::Event back;
        QVERIFY2(parseEventMessage(o, &back, &error), qPrintable(error));
        QCOMPARE(back, event);
        QVERIFY(!parseEventMessage(simpleMessage(msg::kEvent), &back, &error));

        events::Event second = event;
        second.id = QUuid::createUuid();
        second.originId = QStringLiteral("abc");
        o = roundTrip(eventHistoryMessage({event, second}));
        QCOMPARE(messageType(o), QStringLiteral("event_history"));
        QList<events::Event> history;
        QVERIFY2(parseEventHistory(o, &history, &error), qPrintable(error));
        QCOMPARE(history, (QList<events::Event>{event, second}));
        QVERIFY(parseEventHistory(eventHistoryMessage({}), &history, &error));
        QVERIFY(history.isEmpty());
        o.insert(QStringLiteral("events"), QJsonArray{1});
        QVERIFY(!parseEventHistory(o, &history, &error));

        o = roundTrip(eventsDroppedMessage(17));
        QCOMPARE(messageType(o), QStringLiteral("events_dropped"));
        qint64 count = 0;
        QVERIFY2(parseEventsDropped(o, &count, &error), qPrintable(error));
        QCOMPARE(count, 17);
        QVERIFY(!parseEventsDropped(eventsDroppedMessage(0), &count, &error));
        QCOMPARE(kEventBacklogBytes, 1024 * 1024);
    }

    // P10, Punkt 77
    void resetSettingsMessage()
    {
        const QJsonObject o = dss::resetSettingsMessage(12);
        QCOMPARE(messageType(o), QStringLiteral("reset_settings"));
        qint64 id = 0;
        QString error;
        QVERIFY(parseResetSettings(o, &id, &error));
        QCOMPARE(id, 12);
        QVERIFY(!parseResetSettings(QJsonObject{{QStringLiteral("type"), QStringLiteral("reset_settings")}}, &id, &error));
        QVERIFY(error.contains(QStringLiteral("request_id")));
    }

    void serverStatusMessages()
    {
        ServerStatusInfo info;
        info.enabled = true;
        info.listening = {QStringLiteral("127.0.0.1:8081"), QStringLiteral("192.0.2.20:8081")};
        info.problems = {QStringLiteral("Port 8081 ist belegt")};
        info.invalidUse = QStringLiteral("Eine Browserquelle benutzt eine ungültige Adresse");
        info.pages.insert(QUuid::fromString(QStringLiteral("2b0b3c39-4d0c-4c39-9a0e-6f1f0a3c1d11")), 2);
        const QJsonObject o = serverStatusMessage(info);
        ServerStatusInfo back;
        QString error;
        QVERIFY2(parseServerStatus(o, &back, &error), qPrintable(error));
        QCOMPARE(back, info);
        QVERIFY(parseServerStatus(serverStatusMessage(ServerStatusInfo()), &back, &error));
        QCOMPARE(back, ServerStatusInfo());
        QCOMPARE(serverStatusMessage(ServerStatusInfo()).value(QStringLiteral("invalid_use")), QJsonValue(QJsonValue::Null));
        QJsonObject bad = o;
        bad.insert(QStringLiteral("problems"), QJsonArray{1});
        QVERIFY(!parseServerStatus(bad, &back, &error));
        bad = o;
        bad.insert(QStringLiteral("pages"), QJsonObject{{QStringLiteral("keine-kennung"), 1}});
        QVERIFY(!parseServerStatus(bad, &back, &error));
        bad = o;
        bad.remove(QStringLiteral("enabled"));
        QVERIFY(!parseServerStatus(bad, &back, &error));
    }

    // P16 B2: background_files hin und zurück; gültig, fehlt, ungültig; Widersprüche abgewiesen
    void backgroundFilesMessages()
    {
        BackgroundFilesInfo info;
        info.at(BackgroundFileKind::Image) = {true, QString(64, QLatin1Char('a')), 1920, 1080, QString()};
        info.at(BackgroundFileKind::Waves) = {true, QString(), 0, 0, QStringLiteral("maske-wellen.png: PNG ohne Alpha")};
        const QJsonObject o = backgroundFilesMessage(info);
        QCOMPARE(o.value(QStringLiteral("type")).toString(), QStringLiteral("background_files"));
        const QJsonObject glow = o.value(QStringLiteral("glow")).toObject();
        QCOMPARE(glow.value(QStringLiteral("present")), QJsonValue(false));
        QCOMPARE(glow.value(QStringLiteral("sha256")), QJsonValue(QJsonValue::Null));
        QCOMPARE(glow.value(QStringLiteral("error")), QJsonValue(QJsonValue::Null));
        QCOMPARE(o.value(QStringLiteral("image")).toObject().value(QStringLiteral("width")).toInt(), 1920);
        BackgroundFilesInfo back;
        QString error;
        QVERIFY2(parseBackgroundFiles(o, &back, &error), qPrintable(error));
        QCOMPARE(back, info);
        QVERIFY(back.at(BackgroundFileKind::Image).valid());
        QVERIFY(!back.at(BackgroundFileKind::Waves).valid());

        const auto changed = [&o](const char *file, const char *key, const QJsonValue &value) {
            QJsonObject f = o.value(QLatin1String(file)).toObject();
            f.insert(QLatin1String(key), value);
            QJsonObject m = o;
            m.insert(QLatin1String(file), f);
            return m;
        };
        for (const QJsonObject &bad :
             {changed("image", "sha256", QStringLiteral("ABC")),            // keine Prüfsumme
              changed("image", "width", 0),                                 // gültig ohne Masse
              changed("image", "width", kBackgroundFileMaxSide + 1),
              changed("image", "present", QStringLiteral("ja")),
              changed("waves", "sha256", QString(64, QLatin1Char('b'))),   // ungültig mit Prüfsumme
              changed("glow", "error", QStringLiteral("fehlt")),            // fehlt mit Meldung
              changed("glow", "height", 5)}) {
            QVERIFY(!parseBackgroundFiles(bad, &back, &error));
            QVERIFY(!error.isEmpty());
        }
        QJsonObject missing = o;
        missing.remove(QStringLiteral("waves"));
        QVERIFY(!parseBackgroundFiles(missing, &back, &error));
    }

    // P10b: media_list und import_progress hin und zurück, null für leere Angaben
    void mediaListMessages()
    {
        MediaListData d;
        d.folders = {{QUuid::createUuid(), QStringLiteral("Logos"), QUuid(), true}};
        d.folders.append({QUuid::createUuid(), QStringLiteral("Alt"), d.folders.first().id, false});
        MediaFileData image;
        image.entry = {QStringLiteral("media/") + QString(64, QLatin1Char('a')) + QStringLiteral(".png"),
                       QStringLiteral("logo «neu».png"), d.folders.at(1).id};
        image.kind = MediaKind::Image;
        image.bytes = 19776;
        image.usedIn = {{QUuid::createUuid(), QStringLiteral("Überblick"), QUuid::createUuid(),
                         QStringLiteral("logo.png")}};
        MediaFileData video;
        video.entry = {QStringLiteral("media/") + QString(64, QLatin1Char('b')) + QStringLiteral(".mp4"),
                       QStringLiteral("zaehler.mp4"), QUuid()};
        video.kind = MediaKind::Video;
        video.bytes = qint64(3) << 32; // über 4 GiB
        video.codec = QStringLiteral("hevc");
        video.browserProblem = QStringLiteral("zaehler.mp4 (HEVC) wird in der Browserquelle nicht angezeigt.");
        // P14 t: Ton mit Länge
        MediaFileData sound;
        sound.entry = {QStringLiteral("media/") + QString(64, QLatin1Char('c')) + QStringLiteral(".mp3"),
                       QStringLiteral("glocke.mp3"), QUuid()};
        sound.kind = MediaKind::Audio;
        sound.bytes = 4096;
        sound.durationMs = 2450;
        d.files = {image, video, sound};
        d.error = QStringLiteral("medien.json: kaputt");
        const QJsonObject o = roundTrip(mediaListMessage(d));
        QCOMPARE(messageType(o), QStringLiteral("media_list"));
        MediaListData back;
        QString error;
        QVERIFY2(parseMediaList(o, &back, &error), qPrintable(error));
        QCOMPARE(back, d);
        QVERIFY(back.file(video.entry.file));
        QCOMPARE(back.file(video.entry.file)->codec, QStringLiteral("hevc"));
        // Leere Angaben als null
        const QJsonArray files = o.value(QStringLiteral("files")).toArray();
        QVERIFY(files.at(0).toObject().value(QStringLiteral("codec")).isNull());
        QVERIFY(files.at(0).toObject().value(QStringLiteral("browser_problem")).isNull());
        QVERIFY(files.at(1).toObject().value(QStringLiteral("folder")).isNull());
        QVERIFY(files.at(0).toObject().value(QStringLiteral("duration_ms")).isNull());
        QCOMPARE(files.at(2).toObject().value(QStringLiteral("kind")).toString(), QStringLiteral("audio"));
        QCOMPARE(files.at(2).toObject().value(QStringLiteral("duration_ms")).toInt(), 2450);
        d.error.clear();
        QVERIFY(mediaListMessage(d).value(QStringLiteral("error")).isNull());
        // Unbekannte Art
        QJsonObject bad = o;
        QJsonArray badFiles = files;
        QJsonObject f = badFiles.at(0).toObject();
        f.insert(QStringLiteral("kind"), QStringLiteral("musik"));
        badFiles[0] = f;
        bad.insert(QStringLiteral("files"), badFiles);
        QVERIFY(!parseMediaList(bad, &back, &error));
        // Länge fehlt oder ist 0
        for (const QJsonValue &duration : {QJsonValue(QJsonValue::Undefined), QJsonValue(0)}) {
            QJsonObject s = files.at(2).toObject();
            if (duration.isUndefined())
                s.remove(QStringLiteral("duration_ms"));
            else
                s.insert(QStringLiteral("duration_ms"), duration);
            badFiles = files;
            badFiles[2] = s;
            bad.insert(QStringLiteral("files"), badFiles);
            QVERIFY(!parseMediaList(bad, &back, &error));
        }

        const QList<ImportProgressData> imports = {
            {1, QStringLiteral("gross.webm"), d.folders.first().id, 42},
            {2, QStringLiteral("klein.png"), QUuid(), 100}};
        const QJsonObject p = roundTrip(importProgressMessage(imports));
        QCOMPARE(messageType(p), QStringLiteral("import_progress"));
        QList<ImportProgressData> backImports;
        QVERIFY2(parseImportProgress(p, &backImports, &error), qPrintable(error));
        QCOMPARE(backImports, imports);
        QJsonObject over = importProgressMessage({{1, QStringLiteral("x.png"), QUuid(), 100}});
        QJsonArray list = over.value(QStringLiteral("imports")).toArray();
        QJsonObject entry = list.at(0).toObject();
        entry.insert(QStringLiteral("percent"), 101);
        list[0] = entry;
        over.insert(QStringLiteral("imports"), list);
        QVERIFY(!parseImportProgress(over, &backImports, &error));
    }

    // e2-4b: actions_status meldet den Hauptschalter (enabled) in jedem Zustand, auch bei «stumm»
    void actionsStatusEnabled()
    {
        for (const bool enabled : {true, false}) {
            ActionsStatus status;
            status.state = QStringLiteral("muted");
            status.message = QStringLiteral("stumm: Version im Einsatz läuft");
            status.enabled = enabled;
            const QJsonObject message = roundTrip(actionsStatusMessage(status));
            QCOMPARE(message.value(QStringLiteral("enabled")), QJsonValue(enabled));
            ActionsStatus back;
            QString error;
            QVERIFY2(parseActionsStatus(message, &back, &error), qPrintable(error));
            QCOMPARE(back, status);
        }
    }

    // P16 A5: overlay_chat hin und zurück (über die Zeile), Text, Emote mit Zero-Width, GIF,
    // fade_at_ms null; die Seite bekommt dieselbe Quelle ohne images
    void overlayChatMessages()
    {
        ChatSourceInfo source;
        source.overlayId = QUuid::fromString(QStringLiteral("2b0b3c39-4d0c-4c39-9a0e-6f1f0a3c1d11"));
        source.source = QUuid::fromString(QStringLiteral("7d1e8f20-1111-4c39-9a0e-6f1f0a3c1d22"));
        const QString emote = QString(64, QLatin1Char('a'));
        const QString zeroWidth = QString(64, QLatin1Char('b'));
        const QString gif = QString(64, QLatin1Char('c'));
        ChatMessageInfo m;
        m.id = QStringLiteral("twitch:abc-1");
        m.platform = QStringLiteral("twitch");
        m.name = QStringLiteral("Zuschauer_DSSTest");
        m.nameColor = QStringLiteral("#1E90FF");
        m.icon = true;
        m.iconSize = 26;
        m.nameX = 36.4;
        m.lineHeight = 37.7;
        m.nameBaseline = 26.25;
        m.textBaseline = 26.5;
        m.lines = {{37.7,
                    {{QStringLiteral("Grüezi "), {}, 36.4, 80.125, 0, false, false},
                     {QStringLiteral("Kappa"), emote, 116.5, 37.7, 37.7, false, false},
                     {QStringLiteral("SoSnowy"), zeroWidth, 116.5, 37.7, 37.7, true, true}}}};
        m.gifs = {{gif, 36.4, 75.4, 150.8, 150.8}};
        m.height = 226.2;
        m.top = 12.5;
        m.ageMs = 1234;
        m.fadeAtMs = 60000;
        ChatMessageInfo youtube = m;
        youtube.id = QStringLiteral("youtube:xyz");
        youtube.platform = QStringLiteral("youtube");
        youtube.lines = {};
        youtube.gifs = {};
        youtube.fadeAtMs.reset();
        source.messages = {m, youtube};
        source.images = {{emote, QStringLiteral("https://static-cdn.jtvnw.net/emoticons/v2/25/static/dark/1.0")},
                         {gif, QStringLiteral("https://media4.giphy.com/media/dsstest/giphy.gif")}};
        ChatSourceInfo empty;
        empty.overlayId = source.overlayId;
        empty.source = QUuid::fromString(QStringLiteral("7d1e8f20-2222-4c39-9a0e-6f1f0a3c1d33"));

        const QJsonObject o = roundTrip(overlayChatMessage({source, empty}));
        QCOMPARE(messageType(o), QStringLiteral("overlay_chat"));
        QList<ChatSourceInfo> back;
        QString error;
        QVERIFY2(parseOverlayChat(o, &back, &error), qPrintable(error));
        QCOMPARE(back, (QList<ChatSourceInfo>{source, empty}));
        const QJsonObject first = o.value(QStringLiteral("sources")).toArray().at(0).toObject();
        const QJsonObject message = first.value(QStringLiteral("messages")).toArray().at(1).toObject();
        QCOMPARE(message.value(QStringLiteral("fade_at_ms")), QJsonValue(QJsonValue::Null));
        // Textstück ohne Felder eines Emotes
        const QJsonObject text = first.value(QStringLiteral("messages")).toArray().at(0).toObject()
                                     .value(QStringLiteral("lines")).toArray().at(0).toObject()
                                     .value(QStringLiteral("runs")).toArray().at(0).toObject();
        QVERIFY(!text.contains(QStringLiteral("emote")));
        QVERIFY(!text.contains(QStringLiteral("height")));

        const QJsonObject page = chatSourceToJson(source, false);
        QVERIFY(!page.contains(QStringLiteral("images")));
        QVERIFY(!page.contains(QStringLiteral("overlay_id")));
        QCOMPARE(page.value(QStringLiteral("messages")), first.value(QStringLiteral("messages")));

        // Ungültig: falsche Plattform, Lage kein Zahl, Bild-Adresse kein Text, fehlende Liste
        const auto withMessage = [&](const std::function<void(QJsonObject &)> &change) {
            QJsonObject bad = o;
            QJsonArray sources = bad.value(QStringLiteral("sources")).toArray();
            QJsonObject s = sources.at(0).toObject();
            QJsonArray messages = s.value(QStringLiteral("messages")).toArray();
            QJsonObject msg = messages.at(0).toObject();
            change(msg);
            messages[0] = msg;
            s.insert(QStringLiteral("messages"), messages);
            sources[0] = s;
            bad.insert(QStringLiteral("sources"), sources);
            return bad;
        };
        QVERIFY(!parseOverlayChat(withMessage([](QJsonObject &m) { m.insert(QStringLiteral("platform"), QStringLiteral("kick")); }), &back, &error));
        QVERIFY(!parseOverlayChat(withMessage([](QJsonObject &m) { m.insert(QStringLiteral("top"), QStringLiteral("12")); }), &back, &error));
        QVERIFY(!parseOverlayChat(withMessage([](QJsonObject &m) { m.insert(QStringLiteral("age_ms"), -1); }), &back, &error));
        QVERIFY(!parseOverlayChat(withMessage([](QJsonObject &m) { m.remove(QStringLiteral("lines")); }), &back, &error));
        QVERIFY(!parseOverlayChat(withMessage([](QJsonObject &m) {
            m.insert(QStringLiteral("lines"), QJsonArray{QJsonObject{{QStringLiteral("y"), 0},
                                                                     {QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("x")}}}}}});
        }), &back, &error));
        QJsonObject bad = o;
        QJsonArray sources = bad.value(QStringLiteral("sources")).toArray();
        QJsonObject s = sources.at(0).toObject();
        s.insert(QStringLiteral("images"), QJsonObject{{emote, 1}});
        sources[0] = s;
        bad.insert(QStringLiteral("sources"), sources);
        QVERIFY(!parseOverlayChat(bad, &back, &error));
        bad.remove(QStringLiteral("sources"));
        QVERIFY(!parseOverlayChat(bad, &back, &error));
        QVERIFY(parseOverlayChat(overlayChatMessage({}), &back, &error));
        QVERIFY(back.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestProtocol)
#include "tst_protocol.moc"
