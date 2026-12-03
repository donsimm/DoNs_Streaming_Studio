// Prüft das Overlay-Modell ohne Dateien: Adresse aus dem Namen, Prüfungen, Bearbeiten,
// Umwandlung nach JSON und zurück.

#include "address.h"
#include "overlay.h"
#include "overlayjson.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>

using namespace dss;

namespace {

const QString kMediaPng = QStringLiteral("media/") + QString(64, QLatin1Char('a')) + QStringLiteral(".png");
const QString kMediaWebm = QStringLiteral("media/") + QString(64, QLatin1Char('b')) + QStringLiteral(".webm");
const QString kMediaTtf = QStringLiteral("media/") + QString(64, QLatin1Char('c')) + QStringLiteral(".ttf");

Source makeImage()
{
    Source s;
    s.id = QUuid::createUuid();
    s.kind = SourceKind::Image;
    s.name = QStringLiteral("bild1.png");
    s.x = -20;
    s.y = 30;
    s.width = 256;
    s.height = 128;
    s.rotation = 125;
    s.file = kMediaPng;
    return s;
}

Source makeVideo()
{
    Source s = makeImage();
    s.id = QUuid::createUuid();
    s.kind = SourceKind::Video;
    s.name = QStringLiteral("alpha.webm");
    s.visible = false;
    s.file = kMediaWebm;
    s.loop = true;
    return s;
}

Source makeText()
{
    Source s;
    s.id = QUuid::createUuid();
    s.kind = SourceKind::Text;
    s.name = QStringLiteral("Text: Willkommen");
    s.width = 800;
    s.height = 200;
    s.text.content = QStringLiteral("Willkommen\nZweite Zeile");
    s.text.fontFile = kMediaTtf;
    s.text.weight = 700;
    s.text.italic = true;
    s.text.fontSize = 64;
    s.text.color = QStringLiteral("#FFCC00C0");
    s.text.align = TextAlign::Center;
    return s;
}

Overlay makeOverlay()
{
    Overlay o;
    o.id = QUuid::createUuid();
    o.name = QStringLiteral("Überblick Start");
    o.address = QStringLiteral("ueberblick-start");
    o.width = 1920;
    o.height = 1080;
    o.sources = {makeImage(), makeVideo(), makeText()};
    return o;
}

// Entfernt flip_horizontal und flip_vertical aus allen Quellen (Format vor Version 3, P09b).
void removeFlipFields(QJsonObject &o)
{
    QJsonArray sources = o.value(QStringLiteral("sources")).toArray();
    for (qsizetype i = 0; i < sources.size(); ++i) {
        QJsonObject s = sources.at(i).toObject();
        s.remove(QStringLiteral("flip_horizontal"));
        s.remove(QStringLiteral("flip_vertical"));
        sources[i] = s;
    }
    o.insert(QStringLiteral("sources"), sources);
}

// Entfernt hold_at_end aus allen Videoquellen (Format 1, vor P09).
void removeHoldAtEnd(QJsonObject &o)
{
    QJsonArray sources = o.value(QStringLiteral("sources")).toArray();
    for (qsizetype i = 0; i < sources.size(); ++i) {
        QJsonObject s = sources.at(i).toObject();
        if (s.contains(QStringLiteral("video"))) {
            QJsonObject video = s.value(QStringLiteral("video")).toObject();
            video.remove(QStringLiteral("hold_at_end"));
            s.insert(QStringLiteral("video"), video);
        }
        sources[i] = s;
    }
    o.insert(QStringLiteral("sources"), sources);
}

// Entfernt volume und muted aus allen Videoquellen (Format vor Version 5, P12b).
void removeVolumeFields(QJsonObject &o)
{
    QJsonArray sources = o.value(QStringLiteral("sources")).toArray();
    for (qsizetype i = 0; i < sources.size(); ++i) {
        QJsonObject s = sources.at(i).toObject();
        if (s.contains(QStringLiteral("video"))) {
            QJsonObject video = s.value(QStringLiteral("video")).toObject();
            video.remove(QStringLiteral("volume"));
            video.remove(QStringLiteral("muted"));
            s.insert(QStringLiteral("video"), video);
        }
        sources[i] = s;
    }
    o.insert(QStringLiteral("sources"), sources);
}

// Ändert in der JSON-Darstellung eines Overlays einen Wert und liest wieder ein.
QString parseError(const std::function<void(QJsonObject &)> &change)
{
    QJsonObject o = overlayToJson(makeOverlay());
    change(o);
    Overlay result;
    QString error;
    if (overlayFromJson(o, &result, &error))
        return QString();
    return error.isEmpty() ? QStringLiteral("(leere Meldung)") : error;
}

void setInSource(QJsonObject &o, int index, const QString &key, const QJsonValue &value)
{
    QJsonArray sources = o.value(QStringLiteral("sources")).toArray();
    QJsonObject s = sources.at(index).toObject();
    s.insert(key, value);
    sources[index] = s;
    o.insert(QStringLiteral("sources"), sources);
}

// Setzt einen Wert im Eigenschaftsobjekt einer Quelle ("text", "image", "video");
// Undefined entfernt das Feld.
void setInKind(QJsonObject &o, int index, const QString &kindKey, const QString &key,
               const QJsonValue &value)
{
    QJsonArray sources = o.value(QStringLiteral("sources")).toArray();
    QJsonObject s = sources.at(index).toObject();
    QJsonObject t = s.value(kindKey).toObject();
    if (value.isUndefined())
        t.remove(key);
    else
        t.insert(key, value);
    s.insert(kindKey, t);
    sources[index] = s;
    o.insert(QStringLiteral("sources"), sources);
}

void setInText(QJsonObject &o, const QString &key, const QJsonValue &value)
{
    setInKind(o, 2, QStringLiteral("text"), key, value);
}

} // namespace

class TestOverlayModel : public QObject
{
    Q_OBJECT

private slots:
    void addressFromName_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("expected");
        QTest::newRow("Beispiel") << QStringLiteral("Überblick Start") << QStringLiteral("ueberblick-start");
        QTest::newRow("Umlaute") << QStringLiteral("ÄÖÜ äöü") << QStringLiteral("aeoeue-aeoeue");
        QTest::newRow("Umlaut zerlegt") << QStringLiteral("Über") << QStringLiteral("ueber");
        QTest::newRow("Akzente") << QStringLiteral("Café Crème à l'Hôtel")
                                 << QStringLiteral("cafe-creme-a-l-hotel");
        QTest::newRow("Akzente gross") << QStringLiteral("ÉCOLE Ñandú") << QStringLiteral("ecole-nandu");
        QTest::newRow("Sonderzeichen") << QStringLiteral("Chat & Alerts #2!") << QStringLiteral("chat-alerts-2");
        QTest::newRow("Rand und Mehrfach") << QStringLiteral("  --Hallo!!   Welt--  ")
                                           << QStringLiteral("hallo-welt");
        QTest::newRow("nur Sonderzeichen") << QStringLiteral("!!! ???") << QStringLiteral("overlay");
        QTest::newRow("leer") << QString() << QStringLiteral("overlay");
        QTest::newRow("Ziffern") << QStringLiteral("1080p 60") << QStringLiteral("1080p-60");
        // ß/æ/ø/ł haben keine Unicode-Zerlegung, eigene Regel (entschieden nach P04)
        QTest::newRow("Eszett") << QStringLiteral("Straße") << QStringLiteral("strasse");
        QTest::newRow("Eszett gross") << QStringLiteral("STRAẞE") << QStringLiteral("strasse");
        QTest::newRow("ae") << QStringLiteral("Æble æble") << QStringLiteral("aeble-aeble");
        QTest::newRow("oe") << QStringLiteral("Øl øl") << QStringLiteral("oel-oel");
        QTest::newRow("l") << QStringLiteral("Łódź łąka") << QStringLiteral("lodz-laka");
        QTest::newRow("gemischt") << QStringLiteral("Grüße aus Køge") << QStringLiteral("gruesse-aus-koege");
        QTest::newRow("Emoji") << QStringLiteral("Live 🎮 Start") << QStringLiteral("live-start");
    }

    void addressFromName()
    {
        QFETCH(QString, name);
        QFETCH(QString, expected);
        QCOMPARE(dss::addressFromName(name), expected);
        QVERIFY(validateAddress(expected).isEmpty());
    }

    void uniqueAddress()
    {
        QCOMPARE(dss::uniqueAddress(QStringLiteral("start"), {}), QStringLiteral("start"));
        QCOMPARE(dss::uniqueAddress(QStringLiteral("start"), {QStringLiteral("start")}),
                 QStringLiteral("start-2"));
        QCOMPARE(dss::uniqueAddress(QStringLiteral("start"),
                                    {QStringLiteral("start"), QStringLiteral("start-2")}),
                 QStringLiteral("start-3"));
        QCOMPARE(dss::uniqueAddress(QStringLiteral("start"), {QStringLiteral("start-2")}),
                 QStringLiteral("start"));
    }

    void validOverlayAccepted()
    {
        QCOMPARE(validateOverlay(makeOverlay()), QString());
        Overlay o = makeOverlay();
        o.width = kOverlayMaxWidth;
        o.height = kOverlayMaxHeight;
        o.sources[0].rotation = kRotationMax;
        o.sources[0].width = 1;
        o.sources[0].height = 1;
        o.sources[0].x = -100000;
        o.sources[2].text.weight = kFontWeightMin;
        o.sources[2].text.content.clear();
        QCOMPARE(validateOverlay(o), QString());
        o.sources[2].text.weight = kFontWeightMax;
        o.sources[2].text.color = QStringLiteral("#ffcc00c0");
        QCOMPARE(validateOverlay(o), QString());
    }

    void invalidValuesRejected_data()
    {
        QTest::addColumn<int>("caseNumber");
        QTest::addColumn<QString>("expectedPart");
        QTest::newRow("Drehung 3600") << 1 << QStringLiteral("Drehung 3600");
        QTest::newRow("Drehung -1") << 2 << QStringLiteral("Drehung -1");
        QTest::newRow("Breite Quelle 0") << 3 << QStringLiteral("Breite 0");
        QTest::newRow("Höhe Quelle 0") << 4 << QStringLiteral("Höhe 0");
        QTest::newRow("Name leer") << 5 << QStringLiteral("Name des Overlays");
        QTest::newRow("Name nur Leerzeichen") << 6 << QStringLiteral("Name des Overlays");
        QTest::newRow("Overlay Breite 0") << 7 << QStringLiteral("Breite 0");
        QTest::newRow("Overlay Breite 7681") << 8 << QStringLiteral("Breite 7681");
        QTest::newRow("Overlay Höhe 4321") << 9 << QStringLiteral("Höhe 4321");
        QTest::newRow("Farbe ohne Alpha") << 10 << QStringLiteral("Farbe");
        QTest::newRow("Gewicht 99") << 11 << QStringLiteral("Gewicht 99");
        QTest::newRow("Gewicht 901") << 12 << QStringLiteral("Gewicht 901");
        QTest::newRow("Schriftgrösse 0") << 13 << QStringLiteral("Schriftgrösse 0");
        QTest::newRow("Dateiverweis") << 14 << QStringLiteral("Dateiverweis");
        QTest::newRow("Adresse") << 15 << QStringLiteral("Adresse");
        QTest::newRow("Quellname leer") << 16 << QStringLiteral("Name der Quelle");
        QTest::newRow("Kennung doppelt") << 17 << QStringLiteral("mehrfach");
        QTest::newRow("Schriftdatei fehlt") << 18 << QStringLiteral("Schriftdatei");
        QTest::newRow("Wiederholen bei Bild") << 19 << QStringLiteral("nur bei Quellen der Art Video");
        QTest::newRow("Wiederholen bei Text") << 20 << QStringLiteral("nur bei Quellen der Art Video");
        QTest::newRow("Am Ende anhalten bei Bild") << 21 << QStringLiteral("Am Ende anhalten gibt es nur");
        QTest::newRow("Am Ende anhalten bei Text") << 22 << QStringLiteral("Am Ende anhalten gibt es nur");
        QTest::newRow("Lautstärke bei Bild") << 23 << QStringLiteral("Lautstärke und Stumm gibt es nur");
        QTest::newRow("Stumm bei Text") << 24 << QStringLiteral("Lautstärke und Stumm gibt es nur");
        QTest::newRow("Lautstärke 101") << 25 << QStringLiteral("Lautstärke 101");
        QTest::newRow("Lautstärke -1") << 26 << QStringLiteral("Lautstärke -1");
    }

    void invalidValuesRejected()
    {
        QFETCH(int, caseNumber);
        QFETCH(QString, expectedPart);
        Overlay o = makeOverlay();
        switch (caseNumber) {
        case 1: o.sources[0].rotation = 3600; break;
        case 2: o.sources[0].rotation = -1; break;
        case 3: o.sources[0].width = 0; break;
        case 4: o.sources[0].height = 0; break;
        case 5: o.name.clear(); break;
        case 6: o.name = QStringLiteral("   "); break;
        case 7: o.width = 0; break;
        case 8: o.width = 7681; break;
        case 9: o.height = 4321; break;
        case 10: o.sources[2].text.color = QStringLiteral("#FFCC00"); break;
        case 11: o.sources[2].text.weight = 99; break;
        case 12: o.sources[2].text.weight = 901; break;
        case 13: o.sources[2].text.fontSize = 0; break;
        case 14: o.sources[0].file = QStringLiteral("/home/benutzer/bild.png"); break;
        case 15: o.address = QStringLiteral("Ueberblick Start"); break;
        case 16: o.sources[1].name.clear(); break;
        case 17: o.sources[1].id = o.sources[0].id; break;
        case 18: o.sources[2].text.fontFile.clear(); break;
        case 19: o.sources[0].loop = true; break;
        case 20: o.sources[2].loop = true; break;
        case 21: o.sources[0].holdAtEnd = true; break;
        case 22: o.sources[2].holdAtEnd = true; break;
        case 23: o.sources[0].volume = 50; break;
        case 24: o.sources[2].muted = true; break;
        case 25: o.sources[1].volume = 101; break;
        case 26: o.sources[1].volume = -1; break;
        }
        const QString error = validateOverlay(o);
        QVERIFY2(error.contains(expectedPart), qPrintable(error));
    }

    void editSources()
    {
        Overlay o = makeOverlay();
        const QUuid image = o.sources[0].id;
        const QUuid video = o.sources[1].id;
        const QUuid text = o.sources[2].id;

        QCOMPARE(moveSourceForward(&o, image), QString());
        QCOMPARE(o.sources[0].id, video);
        QCOMPARE(o.sources[1].id, image);
        QCOMPARE(moveSourceBackward(&o, image), QString());
        QCOMPARE(o.sources[0].id, image);
        QVERIFY(!moveSourceBackward(&o, image).isEmpty()); // schon ganz hinten
        QVERIFY(!moveSourceForward(&o, text).isEmpty());   // schon ganz vorne

        QCOMPARE(setSourceVisible(&o, image, false), QString());
        QCOMPARE(o.sources[0].visible, false);

        QCOMPARE(setSourceGeometry(&o, text, -50, -60, 300, 100, 3599), QString());
        QCOMPARE(o.sources[2].x, -50);
        QCOMPARE(o.sources[2].y, -60);
        QCOMPARE(o.sources[2].width, 300);
        QCOMPARE(o.sources[2].height, 100);
        QCOMPARE(o.sources[2].rotation, 3599);

        // Ungültig: nichts wird geändert, auch nicht teilweise
        const Overlay before = o;
        QVERIFY(!setSourceGeometry(&o, text, 1, 2, 3, 4, 3600).isEmpty());
        QVERIFY(!setSourceGeometry(&o, text, 1, 2, 0, 4, 0).isEmpty());
        QVERIFY(!setSourceGeometry(&o, QUuid::createUuid(), 1, 2, 3, 4, 0).isEmpty());
        QCOMPARE(o, before);

        Source invalid = makeImage();
        invalid.rotation = 3600;
        QVERIFY(!addSource(&o, invalid).isEmpty());
        QVERIFY(!addSource(&o, o.sources[0]).isEmpty()); // Kennung schon vergeben
        QCOMPARE(o, before);

        Source added = makeImage();
        QCOMPARE(addSource(&o, added), QString());
        QCOMPARE(o.sources.last().id, added.id); // neue Quelle liegt zuoberst

        QCOMPARE(removeSource(&o, video), QString());
        QCOMPARE(sourceIndex(o, video), -1);
        QVERIFY(!removeSource(&o, video).isEmpty());
    }

    void rotationDisplay()
    {
        QCOMPARE(dss::rotationDisplay(0), QStringLiteral("0.0 °"));
        QCOMPARE(dss::rotationDisplay(125), QStringLiteral("12.5 °"));
        QCOMPARE(dss::rotationDisplay(3599), QStringLiteral("359.9 °"));
    }

    void jsonRoundTrip()
    {
        const Overlay original = makeOverlay();
        Overlay loaded;
        QString error;
        QVERIFY2(parseOverlay(serializeOverlay(original), &loaded, &error), qPrintable(error));
        QCOMPARE(loaded, original);
        QCOMPARE(loaded.sources[1].loop, true);
        QCOMPARE(overlayToJson(original).value(QStringLiteral("format_version")).toInt(), 8); // seit P17b-3
    }

    // P16 G1 (Plan Abschnitt 2): Arten chat und background, Format 6. Standardwerte, Felder in
    // der Datei, Grenzen, Version 5 kennt die Arten nicht.
    void chatAndBackground()
    {
        // Standardwerte beim Hinzufügen
        const ChatProperties chatDefaults;
        QCOMPARE(chatDefaults.platforms, ChatPlatforms::Both);
        QCOMPARE(chatDefaults.fontSize, 26);
        QCOMPARE(chatDefaults.maxMessages, 0);
        QCOMPARE(chatDefaults.fadeAfterS, 60);
        QCOMPARE(chatDefaults.textColor, QStringLiteral("#F4F4F5FF"));
        QCOMPARE(chatDefaults.shadow, true);
        QCOMPARE(chatDefaults.platformIcon, true);
        const BackgroundProperties backgroundDefaults;
        QCOMPARE(backgroundDefaults.saturation, 50);
        QCOMPARE(backgroundDefaults.glow, 20);
        QCOMPARE(backgroundDefaults.bar, true);
        QCOMPARE(backgroundDefaults.barHeight, 12);

        Overlay original = makeOverlay();
        Source background;
        background.id = QUuid::createUuid();
        background.kind = SourceKind::Background;
        background.name = QStringLiteral("Hintergrund");
        background.width = 1920;
        background.height = 1080;
        background.background.bar = false;
        Source chat;
        chat.id = QUuid::createUuid();
        chat.kind = SourceKind::Chat;
        chat.name = QStringLiteral("Chat");
        chat.x = 1380;
        chat.y = 420;
        chat.width = 520;
        chat.height = 640;
        chat.chat.platforms = ChatPlatforms::YouTube;
        chat.chat.fontFile = kMediaTtf;
        chat.chat.nameFontFile = kMediaPng; // nur ein Verweis; ob es eine Schrift ist, prüft die Datei nicht
        chat.chat.fadeAfterS = 0;
        chat.chat.shadow = false;
        original.sources.prepend(background); // ganz hinten
        original.sources.append(chat);

        const QJsonObject o = overlayToJson(original);
        QCOMPARE(o.value(QStringLiteral("format_version")).toInt(), 8);
        const QJsonArray sources = o.value(QStringLiteral("sources")).toArray();
        const QJsonObject b = sources.at(0).toObject();
        QCOMPARE(b.value(QStringLiteral("kind")), QJsonValue(QStringLiteral("background")));
        QCOMPARE(b.value(QStringLiteral("background")).toObject(),
                 (QJsonObject{{QStringLiteral("saturation"), 50},
                              {QStringLiteral("glow"), 20}, {QStringLiteral("bar"), false},
                              {QStringLiteral("bar_height"), 12}}));
        const QJsonObject c = sources.at(4).toObject();
        QCOMPARE(c.value(QStringLiteral("kind")), QJsonValue(QStringLiteral("chat")));
        QCOMPARE(c.value(QStringLiteral("chat")).toObject(),
                 (QJsonObject{{QStringLiteral("platforms"), QStringLiteral("youtube")},
                              {QStringLiteral("font_file"), kMediaTtf},
                              {QStringLiteral("name_font_file"), kMediaPng},
                              {QStringLiteral("font_size"), 26},
                              {QStringLiteral("max_messages"), 0},
                              {QStringLiteral("fade_after_s"), 0},
                              {QStringLiteral("text_color"), QStringLiteral("#F4F4F5FF")},
                              {QStringLiteral("shadow"), false},
                              {QStringLiteral("platform_icon"), true},
                              {QStringLiteral("newest_at"), QStringLiteral("bottom")}}));
        Overlay loaded;
        QString error;
        QVERIFY2(parseOverlay(QJsonDocument(o).toJson(), &loaded, &error), qPrintable(error));
        QCOMPARE(loaded, original);
        QCOMPARE(sourceMediaReferences(loaded.sources[4]), (QStringList{kMediaTtf, kMediaPng}));
        QVERIFY(sourceMediaReferences(loaded.sources[0]).isEmpty());
        loaded.sources[4].chat.nameFontFile = kMediaTtf;
        QCOMPARE(sourceMediaReferences(loaded.sources[4]), QStringList{kMediaTtf});
        QVERIFY(!originalSize(loaded.sources[0], {{QString(), QSize(10, 10)}}).has_value());

        // Ändert ein Feld (Undefined: entfernt) und liest; leer = gelesen, sonst die Meldung
        const auto parsed = [&](int index, const QString &kindKey, const QString &key,
                                const QJsonValue &value) {
            QJsonObject changed = o;
            setInKind(changed, index, kindKey, key, value);
            Overlay result;
            QString e;
            return parseOverlay(QJsonDocument(changed).toJson(), &result, &e) ? QString() : e;
        };
        const QString kChat = QStringLiteral("chat");
        const QString kBackground = QStringLiteral("background");
        struct Range
        {
            int index;
            QString kindKey;
            QString key;
            int min;
            int max;
        };
        const QList<Range> ranges{
            {4, kChat, QStringLiteral("font_size"), 8, 200},
            {4, kChat, QStringLiteral("max_messages"), 0, 50},
            {4, kChat, QStringLiteral("fade_after_s"), 0, 3600},
            {0, kBackground, QStringLiteral("saturation"), 0, 200},
            {0, kBackground, QStringLiteral("glow"), 0, 100},
            {0, kBackground, QStringLiteral("bar_height"), 4, 100},
        };
        for (const Range &r : ranges) {
            const QString field = QStringLiteral("sources[%1].%2»").arg(r.index).arg(r.kindKey);
            QVERIFY2(parsed(r.index, r.kindKey, r.key, r.min).isEmpty(), qPrintable(r.key));
            QVERIFY2(parsed(r.index, r.kindKey, r.key, r.max).isEmpty(), qPrintable(r.key));
            for (int wrong : {r.min - 1, r.max + 1}) {
                const QString e = parsed(r.index, r.kindKey, r.key, wrong);
                QVERIFY2(e.contains(field) && e.contains(QStringLiteral(" %1 ungültig").arg(wrong)),
                         qPrintable(e));
            }
            QVERIFY(parsed(r.index, r.kindKey, r.key, 1.5).contains(QStringLiteral("ganze Zahl")));
            QVERIFY(parsed(r.index, r.kindKey, r.key, QJsonValue::Undefined)
                        .contains(QStringLiteral("sources[%1].%2.%3»: fehlt")
                                      .arg(r.index).arg(r.kindKey, r.key)));
        }
        QVERIFY(parsed(4, kChat, QStringLiteral("platforms"), QStringLiteral("kick"))
                    .contains(QStringLiteral("«sources[4].chat.platforms»: unbekannt «kick»")));
        for (const QString &p : {QStringLiteral("twitch"), QStringLiteral("youtube"), QStringLiteral("both")})
            QVERIFY(parsed(4, kChat, QStringLiteral("platforms"), p).isEmpty());
        // P17b-3: hue_mode und hue gibt es ab Version 8 nicht mehr
        QVERIFY(parsed(0, kBackground, QStringLiteral("hue_mode"), QStringLiteral("vote"))
                    .contains(QStringLiteral("«sources[0].background.hue_mode»: unbekanntes Feld")));
        QVERIFY(parsed(0, kBackground, QStringLiteral("hue"), 195)
                    .contains(QStringLiteral("«sources[0].background.hue»: unbekanntes Feld")));
        {
            // Version 7: hue_mode und hue Pflicht, gelesen und verworfen; «fixed» ist kein Fehler
            QJsonObject v7 = o;
            v7.insert(QStringLiteral("format_version"), 7);
            const auto parsed7 = [&](const QJsonValue &mode, const QJsonValue &hue) {
                QJsonObject changed = v7;
                setInKind(changed, 0, kBackground, QStringLiteral("hue_mode"), mode);
                setInKind(changed, 0, kBackground, QStringLiteral("hue"), hue);
                Overlay result;
                QString e;
                return parseOverlay(QJsonDocument(changed).toJson(), &result, &e) ? QString() : e;
            };
            for (const QString &mode : {QStringLiteral("vote"), QStringLiteral("fixed")})
                QVERIFY2(parsed7(mode, 0).isEmpty(), qPrintable(mode));
            Overlay old;
            QJsonObject fixed = v7;
            setInKind(fixed, 0, kBackground, QStringLiteral("hue_mode"), QStringLiteral("fixed"));
            setInKind(fixed, 0, kBackground, QStringLiteral("hue"), 40);
            QVERIFY2(parseOverlay(QJsonDocument(fixed).toJson(), &old, &error), qPrintable(error));
            QCOMPARE(old.sources[0].background, loaded.sources[0].background);
            QVERIFY(parsed7(QStringLiteral("random"), 0)
                        .contains(QStringLiteral("«sources[0].background.hue_mode»: unbekannt «random»")));
            QVERIFY(parsed7(QStringLiteral("vote"), QJsonValue::Undefined)
                        .contains(QStringLiteral("«sources[0].background.hue»: fehlt")));
        }
        QVERIFY(parsed(4, kChat, QStringLiteral("text_color"), QStringLiteral("#FFF"))
                    .contains(QStringLiteral("#RRGGBBAA")));
        QVERIFY(parsed(4, kChat, QStringLiteral("name_font_file"), QStringLiteral("schrift.ttf"))
                    .contains(QStringLiteral("Schriftdatei des Namens")));
        QVERIFY(parsed(4, kChat, QStringLiteral("shadow"), 1).contains(QStringLiteral("muss true oder false")));
        QVERIFY(parsed(0, kBackground, QStringLiteral("bar"), QJsonValue::Undefined)
                    .contains(QStringLiteral("«sources[0].background.bar»: fehlt")));
        QVERIFY(parsed(4, kChat, QStringLiteral("file"), kMediaPng)
                    .contains(QStringLiteral("«sources[4].chat.file»: unbekanntes Feld")));
        QVERIFY(parsed(0, kBackground, QStringLiteral("font_size"), 26)
                    .contains(QStringLiteral("«sources[0].background.font_size»: unbekanntes Feld")));

        // Video-Felder gibt es bei den neuen Arten nicht.
        SourceChanges loop;
        loop.loop = true;
        QVERIFY(updateSource(&loaded, loaded.sources[0].id, loop).contains(QStringLiteral("Wiederholen")));

        // Version 5 kennt die Arten nicht: «unbekannte Art», auch wenn alles andere stimmt.
        for (int index : {0, 4}) {
            QJsonObject v5 = o;
            QJsonArray s = v5.value(QStringLiteral("sources")).toArray();
            QJsonArray only{s.at(index)};
            v5.insert(QStringLiteral("sources"), only);
            QVERIFY2(parseOverlay(QJsonDocument(v5).toJson(), &loaded, &error), qPrintable(error));
            v5.insert(QStringLiteral("format_version"), 5);
            QVERIFY(!parseOverlay(QJsonDocument(v5).toJson(), &loaded, &error));
            QVERIFY2(error.contains(QStringLiteral("unbekannte Art «%1», erlaubt sind text, image, video")
                                        .arg(index == 0 ? kBackground : kChat)),
                     qPrintable(error));
        }
    }

    // P17 G1 (Plan Abschnitt 2): Feld chat.newest_at und Art color_area, Format 7. Standardwerte,
    // Felder in der Datei, Grenzen, Version 6 kennt beides nicht.
    void newestAtAndColorArea()
    {
        // Standardwerte beim Hinzufügen
        QCOMPARE(ChatProperties().newestAt, ChatNewestAt::Bottom);
        const ColorAreaProperties areaDefaults;
        QCOMPARE(areaDefaults.shape, ColorAreaShape::Frame);
        QCOMPARE(areaDefaults.border, 12);
        QCOMPARE(areaDefaults.radius, 16);
        QCOMPARE(areaDefaults.glow, false);
        // Kasten beim Hinzufügen: 664 × 384 mittig, sonst das ganze Overlay
        QCOMPARE(colorAreaSourceDefaultRect(1920, 1080), QRect(628, 348, 664, 384));
        QCOMPARE(colorAreaSourceDefaultRect(1281, 721), QRect(308, 168, 664, 384));
        QCOMPARE(colorAreaSourceDefaultRect(664, 384), QRect(0, 0, 664, 384));
        QCOMPARE(colorAreaSourceDefaultRect(663, 1080), QRect(0, 0, 663, 1080));
        QCOMPARE(colorAreaSourceDefaultRect(1920, 383), QRect(0, 0, 1920, 383));

        Overlay original = makeOverlay();
        Source area;
        area.id = QUuid::createUuid();
        area.kind = SourceKind::ColorArea;
        area.name = QStringLiteral("Farbfläche");
        area.x = 628;
        area.y = 348;
        area.width = 664;
        area.height = 384;
        area.colorArea.shape = ColorAreaShape::Fill;
        area.colorArea.radius = 0;
        area.colorArea.glow = true;
        Source chat;
        chat.id = QUuid::createUuid();
        chat.kind = SourceKind::Chat;
        chat.name = QStringLiteral("Chat");
        chat.width = 520;
        chat.height = 640;
        chat.chat.fontFile = kMediaTtf;
        chat.chat.nameFontFile = kMediaTtf;
        chat.chat.newestAt = ChatNewestAt::Top;
        original.sources.append(area);
        original.sources.append(chat);

        const QJsonObject o = overlayToJson(original);
        QCOMPARE(o.value(QStringLiteral("format_version")).toInt(), 8);
        const QJsonArray sources = o.value(QStringLiteral("sources")).toArray();
        const QJsonObject a = sources.at(3).toObject();
        QCOMPARE(a.value(QStringLiteral("kind")), QJsonValue(QStringLiteral("color_area")));
        QCOMPARE(a.value(QStringLiteral("color_area")).toObject(),
                 (QJsonObject{{QStringLiteral("shape"), QStringLiteral("fill")},
                              {QStringLiteral("border"), 12}, {QStringLiteral("radius"), 0},
                              {QStringLiteral("glow"), true}}));
        QCOMPARE(sources.at(4).toObject().value(QStringLiteral("chat")).toObject()
                     .value(QStringLiteral("newest_at")),
                 QJsonValue(QStringLiteral("top")));
        Overlay loaded;
        QString error;
        QVERIFY2(parseOverlay(QJsonDocument(o).toJson(), &loaded, &error), qPrintable(error));
        QCOMPARE(loaded, original);
        QVERIFY(sourceMediaReferences(loaded.sources[3]).isEmpty());
        QVERIFY(!originalSize(loaded.sources[3], {{QString(), QSize(10, 10)}}).has_value());

        const auto parsed = [&](int index, const QString &kindKey, const QString &key,
                                const QJsonValue &value) {
            QJsonObject changed = o;
            setInKind(changed, index, kindKey, key, value);
            Overlay result;
            QString e;
            return parseOverlay(QJsonDocument(changed).toJson(), &result, &e) ? QString() : e;
        };
        const QString kArea = QStringLiteral("color_area");
        const QString kChat = QStringLiteral("chat");
        struct Range
        {
            QString key;
            int min;
            int max;
        };
        for (const Range &r : {Range{QStringLiteral("border"), 1, 500},
                               Range{QStringLiteral("radius"), 0, 2000}}) {
            QVERIFY2(parsed(3, kArea, r.key, r.min).isEmpty(), qPrintable(r.key));
            QVERIFY2(parsed(3, kArea, r.key, r.max).isEmpty(), qPrintable(r.key));
            for (int wrong : {r.min - 1, r.max + 1}) {
                const QString e = parsed(3, kArea, r.key, wrong);
                QVERIFY2(e.contains(QStringLiteral("sources[3].color_area»"))
                             && e.contains(QStringLiteral(" %1 ungültig").arg(wrong)),
                         qPrintable(e));
            }
            QVERIFY(parsed(3, kArea, r.key, 1.5).contains(QStringLiteral("ganze Zahl")));
            QVERIFY(parsed(3, kArea, r.key, QJsonValue::Undefined)
                        .contains(QStringLiteral("sources[3].color_area.%1»: fehlt").arg(r.key)));
        }
        QVERIFY(parsed(3, kArea, QStringLiteral("shape"), QStringLiteral("frame")).isEmpty());
        QVERIFY(parsed(3, kArea, QStringLiteral("shape"), QStringLiteral("ring"))
                    .contains(QStringLiteral("«sources[3].color_area.shape»: unbekannt «ring»")));
        QVERIFY(parsed(3, kArea, QStringLiteral("glow"), 1).contains(QStringLiteral("muss true oder false")));
        QVERIFY(parsed(3, kArea, QStringLiteral("glow"), QJsonValue::Undefined)
                    .contains(QStringLiteral("«sources[3].color_area.glow»: fehlt")));
        QVERIFY(parsed(3, kArea, QStringLiteral("color"), QStringLiteral("#FFFFFFFF"))
                    .contains(QStringLiteral("«sources[3].color_area.color»: unbekanntes Feld")));
        QVERIFY(parsed(4, kChat, QStringLiteral("newest_at"), QStringLiteral("bottom")).isEmpty());
        QVERIFY(parsed(4, kChat, QStringLiteral("newest_at"), QStringLiteral("left"))
                    .contains(QStringLiteral("«sources[4].chat.newest_at»: unbekannt «left»")));
        QVERIFY(parsed(4, kChat, QStringLiteral("newest_at"), QJsonValue::Undefined)
                    .contains(QStringLiteral("«sources[4].chat.newest_at»: fehlt")));

        // Video-Felder gibt es bei der neuen Art nicht.
        SourceChanges loop;
        loop.loop = true;
        QVERIFY(updateSource(&loaded, loaded.sources[3].id, loop).contains(QStringLiteral("Wiederholen")));

        // Version 6 kennt color_area nicht und newest_at nicht.
        QJsonObject v6 = o;
        QJsonArray s = v6.value(QStringLiteral("sources")).toArray();
        v6.insert(QStringLiteral("sources"), QJsonArray{s.at(3)});
        v6.insert(QStringLiteral("format_version"), 6);
        QVERIFY(!parseOverlay(QJsonDocument(v6).toJson(), &loaded, &error));
        QVERIFY2(error.contains(QStringLiteral(
                     "unbekannte Art «color_area», erlaubt sind text, image, video, chat, background")),
                 qPrintable(error));
        v6.insert(QStringLiteral("sources"), QJsonArray{s.at(4)});
        QVERIFY(!parseOverlay(QJsonDocument(v6).toJson(), &loaded, &error));
        QVERIFY2(error.contains(QStringLiteral("«sources[0].chat.newest_at»: unbekanntes Feld")),
                 qPrintable(error));
        // Ohne newest_at liest Version 6 den Chat mit «unten» und schreibt Version 7.
        setInKind(v6, 0, kChat, QStringLiteral("newest_at"), QJsonValue::Undefined);
        QVERIFY2(parseOverlay(QJsonDocument(v6).toJson(), &loaded, &error), qPrintable(error));
        QCOMPARE(loaded.sources[0].chat.newestAt, ChatNewestAt::Bottom);
        const QJsonObject saved = overlayToJson(loaded);
        QCOMPARE(saved.value(QStringLiteral("format_version")).toInt(), 8);
        QCOMPARE(saved.value(QStringLiteral("sources")).toArray().at(0).toObject()
                     .value(QStringLiteral("chat")).toObject().value(QStringLiteral("newest_at")),
                 QJsonValue(QStringLiteral("bottom")));
    }

    // P12b b5 (Antwort 3 des Nutzers): Lautstärke und Stumm je Videoquelle, Format 5.
    void volumeFields()
    {
        Overlay original = makeOverlay();
        QCOMPARE(original.sources[1].volume, 100); // neue Quellen: 100 %, nicht stumm
        QCOMPARE(original.sources[1].muted, false);
        original.sources[1].volume = 0;
        original.sources[1].muted = true;
        const QJsonObject o = overlayToJson(original);
        QCOMPARE(o.value(QStringLiteral("format_version")).toInt(), 8);
        const QJsonArray sources = o.value(QStringLiteral("sources")).toArray();
        const QJsonObject video = sources.at(1).toObject().value(QStringLiteral("video")).toObject();
        QCOMPARE(video.value(QStringLiteral("volume")), QJsonValue(0));
        QCOMPARE(video.value(QStringLiteral("muted")), QJsonValue(true));
        // Bild und Text haben keine Felder volume und muted.
        QVERIFY(!sources.at(0).toObject().value(QStringLiteral("image")).toObject().contains(QStringLiteral("volume")));
        QVERIFY(!sources.at(2).toObject().value(QStringLiteral("text")).toObject().contains(QStringLiteral("muted")));
        Overlay loaded;
        QString error;
        QVERIFY2(parseOverlay(QJsonDocument(o).toJson(), &loaded, &error), qPrintable(error));
        QCOMPARE(loaded, original);

        // Version 5: beide Pflicht; volume ganze Zahl 0 bis 100, muted true/false
        const auto rejected = [&](const QString &key, const QJsonValue &value) {
            QJsonObject changed = o;
            setInKind(changed, 1, QStringLiteral("video"), key, value);
            Overlay result;
            QString e;
            if (parseOverlay(QJsonDocument(changed).toJson(), &result, &e))
                return QStringLiteral("(gelesen)");
            return e;
        };
        QVERIFY(rejected(QStringLiteral("volume"), QJsonValue::Undefined).contains(QStringLiteral("sources[1].video.volume»: fehlt")));
        QVERIFY(rejected(QStringLiteral("muted"), QJsonValue::Undefined).contains(QStringLiteral("sources[1].video.muted»: fehlt")));
        QVERIFY(rejected(QStringLiteral("volume"), 101).contains(QStringLiteral("sources[1].video.volume»: muss 0 bis 100")));
        QVERIFY(rejected(QStringLiteral("volume"), -1).contains(QStringLiteral("sources[1].video.volume»: muss 0 bis 100")));
        QVERIFY(rejected(QStringLiteral("volume"), 50.5).contains(QStringLiteral("ganze Zahl")));
        QVERIFY(rejected(QStringLiteral("muted"), 1).contains(QStringLiteral("sources[1].video.muted»: muss true oder false")));
        for (int value : {0, 100}) {
            QJsonObject edge = o;
            setInKind(edge, 1, QStringLiteral("video"), QStringLiteral("volume"), value);
            QVERIFY2(parseOverlay(QJsonDocument(edge).toJson(), &loaded, &error), qPrintable(error));
            QCOMPARE(loaded.sources[1].volume, value);
        }

        // Version 1 bis 4: ohne die Felder 100 und nicht stumm; mit ihnen ungültig (unbekanntes Feld).
        for (int version : {1, 2, 3, 4}) {
            QJsonObject old = overlayToJson(makeOverlay());
            old.insert(QStringLiteral("format_version"), version);
            removeVolumeFields(old);
            if (version < 4)
                old.remove(QStringLiteral("output"));
            if (version < 3)
                removeFlipFields(old);
            if (version < 2)
                removeHoldAtEnd(old);
            QVERIFY2(parseOverlay(QJsonDocument(old).toJson(), &loaded, &error), qPrintable(error));
            QCOMPARE(loaded.sources[1].volume, 100);
            QCOMPARE(loaded.sources[1].muted, false);
            setInKind(old, 1, QStringLiteral("video"), QStringLiteral("volume"), 100);
            QVERIFY(!parseOverlay(QJsonDocument(old).toJson(), &loaded, &error));
            QVERIFY2(error.contains(QStringLiteral("sources[1].video.volume»: unbekanntes Feld")), qPrintable(error));
        }

        // Ändern über SourceChanges; bei Bild und Text abgewiesen, ohne Änderung
        Overlay edited = makeOverlay();
        SourceChanges c;
        c.volume = 40;
        QCOMPARE(updateSource(&edited, edited.sources[1].id, c), QString());
        QCOMPARE(edited.sources[1].volume, 40);
        QCOMPARE(edited.sources[1].muted, false);
        c = SourceChanges();
        c.muted = true;
        QVERIFY(!c.isEmpty());
        QCOMPARE(updateSource(&edited, edited.sources[1].id, c), QString());
        QCOMPARE(edited.sources[1].volume, 40);
        QCOMPARE(edited.sources[1].muted, true);
        const Overlay before = edited;
        c = SourceChanges();
        c.volume = 101;
        QVERIFY(updateSource(&edited, edited.sources[1].id, c).contains(QStringLiteral("Lautstärke 101")));
        c.volume = 50;
        QVERIFY(updateSource(&edited, edited.sources[0].id, c).contains(QStringLiteral("Lautstärke und Stumm")));
        c = SourceChanges();
        c.muted = false;
        QVERIFY(updateSource(&edited, edited.sources[2].id, c).contains(QStringLiteral("Lautstärke und Stumm")));
        QCOMPARE(edited, before);
    }

    // P10 (E-24): Ausgabe ein/aus im Overlay, Format 4.
    void outputField()
    {
        Overlay original = makeOverlay();
        QCOMPARE(original.output, true); // neue Overlays: Ausgabe ein
        original.output = false;
        const QJsonObject o = overlayToJson(original);
        QCOMPARE(o.value(QStringLiteral("format_version")).toInt(), 8);
        QCOMPARE(o.value(QStringLiteral("output")), QJsonValue(false));
        Overlay loaded;
        QString error;
        QVERIFY2(parseOverlay(QJsonDocument(o).toJson(), &loaded, &error), qPrintable(error));
        QCOMPARE(loaded, original);

        // Version 4: Pflicht und true/false
        QJsonObject missing = o;
        missing.remove(QStringLiteral("output"));
        QVERIFY(!parseOverlay(QJsonDocument(missing).toJson(), &loaded, &error));
        QVERIFY2(error.contains(QStringLiteral("output")), qPrintable(error));
        QJsonObject wrong = o;
        wrong.insert(QStringLiteral("output"), 0);
        QVERIFY(!parseOverlay(QJsonDocument(wrong).toJson(), &loaded, &error));
        QVERIFY2(error.contains(QStringLiteral("output")), qPrintable(error));

        // Version 1 bis 3: ohne das Feld, Ausgabe ein; mit ihm ungültig (unbekanntes Feld).
        for (int version : {1, 2, 3}) {
            QJsonObject old = overlayToJson(makeOverlay());
            old.insert(QStringLiteral("format_version"), version);
            old.remove(QStringLiteral("output"));
            removeVolumeFields(old);
            if (version < 3)
                removeFlipFields(old);
            if (version < 2)
                removeHoldAtEnd(old);
            QVERIFY2(parseOverlay(QJsonDocument(old).toJson(), &loaded, &error), qPrintable(error));
            QCOMPARE(loaded.output, true);
            old.insert(QStringLiteral("output"), false);
            QVERIFY(!parseOverlay(QJsonDocument(old).toJson(), &loaded, &error));
            QVERIFY2(error.contains(QStringLiteral("output")), qPrintable(error));
        }
    }

    // P09, Entscheid 9: «Am Ende anhalten» in Modell und Datei (format_version 2).
    void holdAtEnd()
    {
        Overlay original = makeOverlay();
        original.sources[1].loop = false;
        original.sources[1].holdAtEnd = true;
        const QJsonObject json = overlayToJson(original);
        const QJsonObject video = json.value(QStringLiteral("sources")).toArray().at(1).toObject()
                                      .value(QStringLiteral("video")).toObject();
        QCOMPARE(video.value(QStringLiteral("hold_at_end")).toBool(), true);
        QCOMPARE(video.value(QStringLiteral("loop")).toBool(), false);
        // Bild und Text haben kein Feld hold_at_end.
        QVERIFY(!json.value(QStringLiteral("sources")).toArray().at(0).toObject()
                     .value(QStringLiteral("image")).toObject().contains(QStringLiteral("hold_at_end")));
        Overlay loaded;
        QString error;
        QVERIFY2(parseOverlay(serializeOverlay(original), &loaded, &error), qPrintable(error));
        QCOMPARE(loaded.sources[1].holdAtEnd, true);

        // Ändern über SourceChanges; bei Bild abgewiesen, ohne Änderung
        SourceChanges c;
        c.holdAtEnd = false;
        QCOMPARE(updateSource(&loaded, loaded.sources[1].id, c), QString());
        QCOMPARE(loaded.sources[1].holdAtEnd, false);
        const Overlay before = loaded;
        c.holdAtEnd = true;
        QVERIFY(updateSource(&loaded, loaded.sources[0].id, c).contains(QStringLiteral("Am Ende anhalten")));
        QCOMPARE(loaded, before);
    }

    // Alte Dateien (format_version 1, P04 bis P08) laden weiter: ohne hold_at_end, Wert false.
    void formatVersion1Loads()
    {
        const Overlay original = makeOverlay();
        QJsonObject o = overlayToJson(original);
        o.insert(QStringLiteral("format_version"), 1);
        o.remove(QStringLiteral("output")); // erst ab Format 4 (P10)
        removeVolumeFields(o);              // erst ab Format 5 (P12b)
        removeFlipFields(o);
        QJsonArray sources = o.value(QStringLiteral("sources")).toArray();
        QJsonObject s = sources.at(1).toObject();
        QJsonObject video = s.value(QStringLiteral("video")).toObject();
        video.remove(QStringLiteral("hold_at_end"));
        s.insert(QStringLiteral("video"), video);
        sources[1] = s;
        o.insert(QStringLiteral("sources"), sources);
        Overlay loaded;
        QString error;
        QVERIFY2(parseOverlay(QJsonDocument(o).toJson(), &loaded, &error), qPrintable(error));
        QCOMPARE(loaded, original);
        QCOMPARE(loaded.sources[1].holdAtEnd, false);

        // In Version 1 gibt es hold_at_end nicht; in Version 2 muss es da sein.
        video.insert(QStringLiteral("hold_at_end"), true);
        s.insert(QStringLiteral("video"), video);
        sources[1] = s;
        o.insert(QStringLiteral("sources"), sources);
        QVERIFY(!parseOverlay(QJsonDocument(o).toJson(), &loaded, &error));
        QVERIFY2(error.contains(QStringLiteral("hold_at_end")), qPrintable(error));
        QJsonObject v2 = overlayToJson(original);
        v2.insert(QStringLiteral("format_version"), 2);
        v2.remove(QStringLiteral("output")); // erst ab Format 4 (P10)
        removeVolumeFields(v2);
        removeFlipFields(v2);
        QJsonArray sources2 = v2.value(QStringLiteral("sources")).toArray();
        QJsonObject s2 = sources2.at(1).toObject();
        QJsonObject video2 = s2.value(QStringLiteral("video")).toObject();
        video2.remove(QStringLiteral("hold_at_end"));
        s2.insert(QStringLiteral("video"), video2);
        sources2[1] = s2;
        v2.insert(QStringLiteral("sources"), sources2);
        QVERIFY(!parseOverlay(QJsonDocument(v2).toJson(), &loaded, &error));
        QVERIFY2(error.contains(QStringLiteral("hold_at_end")), qPrintable(error));
    }

    // P09b, Entscheid 4: waagrecht und senkrecht gespiegelt je Quelle, Format 3.
    void flipFields()
    {
        Overlay original = makeOverlay();
        original.sources[0].flipHorizontal = true;
        original.sources[2].flipVertical = true;
        original.sources[1].flipHorizontal = true;
        original.sources[1].flipVertical = true;
        const QJsonObject o = overlayToJson(original);
        QCOMPARE(o.value(QStringLiteral("format_version")).toInt(), 8);
        const QJsonObject first = o.value(QStringLiteral("sources")).toArray().at(0).toObject();
        QCOMPARE(first.value(QStringLiteral("flip_horizontal")), QJsonValue(true));
        QCOMPARE(first.value(QStringLiteral("flip_vertical")), QJsonValue(false));
        Overlay loaded;
        QString error;
        QVERIFY2(parseOverlay(QJsonDocument(o).toJson(), &loaded, &error), qPrintable(error));
        QCOMPARE(loaded, original);

        // Ab Version 3: beide Felder Pflicht und true/false
        for (const QString &key : {QStringLiteral("flip_horizontal"), QStringLiteral("flip_vertical")}) {
            QJsonObject missing = o;
            QJsonArray sources = missing.value(QStringLiteral("sources")).toArray();
            QJsonObject s = sources.at(2).toObject();
            s.remove(key);
            sources[2] = s;
            missing.insert(QStringLiteral("sources"), sources);
            QVERIFY(!parseOverlay(QJsonDocument(missing).toJson(), &loaded, &error));
            QVERIFY2(error.contains(QStringLiteral("sources[2].") + key), qPrintable(error));
            s.insert(key, 1);
            sources[2] = s;
            missing.insert(QStringLiteral("sources"), sources);
            QVERIFY(!parseOverlay(QJsonDocument(missing).toJson(), &loaded, &error));
            QVERIFY2(error.contains(key), qPrintable(error));
        }

        // Version 2 (P09, Datei auf dem Studio-PC): ohne die Felder, beide gelten als false;
        // mit ihnen ist die Datei ungültig (unbekanntes Feld).
        QJsonObject v2 = overlayToJson(makeOverlay());
        v2.insert(QStringLiteral("format_version"), 2);
        v2.remove(QStringLiteral("output"));
        removeVolumeFields(v2);
        removeFlipFields(v2);
        QVERIFY2(parseOverlay(QJsonDocument(v2).toJson(), &loaded, &error), qPrintable(error));
        for (const Source &source : loaded.sources) {
            QCOMPARE(source.flipHorizontal, false);
            QCOMPARE(source.flipVertical, false);
        }
        QJsonObject v2flip = o;
        v2flip.insert(QStringLiteral("format_version"), 2);
        v2flip.remove(QStringLiteral("output"));
        removeVolumeFields(v2flip);
        QVERIFY(!parseOverlay(QJsonDocument(v2flip).toJson(), &loaded, &error));
        QVERIFY2(error.contains(QStringLiteral("flip_")), qPrintable(error));
        // Gespeichert wird die neueste Version (7, P17) mit beiden Feldern.
        QCOMPARE(overlayToJson(loaded).value(QStringLiteral("format_version")).toInt(), 8);

        // Ändern über SourceChanges, auch bei Text; Breite und Höhe bleiben positiv.
        Overlay edited = makeOverlay();
        SourceChanges c;
        c.flipHorizontal = true;
        QVERIFY(updateSource(&edited, edited.sources[2].id, c).isEmpty());
        QCOMPARE(edited.sources[2].flipHorizontal, true);
        QCOMPARE(edited.sources[2].flipVertical, false);
        c = SourceChanges();
        c.flipVertical = true;
        c.flipHorizontal = false;
        QVERIFY(updateSource(&edited, edited.sources[2].id, c).isEmpty());
        QCOMPARE(edited.sources[2].flipHorizontal, false);
        QCOMPARE(edited.sources[2].flipVertical, true);
        QVERIFY(!c.isEmpty());
    }

    // P09, Entscheid 5: Auflösung ändern, die Quellen behalten ihre Pixelwerte.
    void overlaySize()
    {
        Overlay o = makeOverlay();
        const QList<Source> sources = o.sources;
        QCOMPARE(setOverlaySize(&o, 1280, 720), QString());
        QCOMPARE(o.width, 1280);
        QCOMPARE(o.height, 720);
        QCOMPARE(o.sources, sources);
        const Overlay before = o;
        QVERIFY(!setOverlaySize(&o, 0, 720).isEmpty());
        QVERIFY(!setOverlaySize(&o, 1280, 4321).isEmpty());
        QCOMPARE(o, before);
    }

    void jsonRejected_data()
    {
        QTest::addColumn<int>("caseNumber");
        QTest::addColumn<QString>("expectedPart");
        QTest::newRow("unbekannte Art") << 1 << QStringLiteral("unbekannte Art «audio»");
        QTest::newRow("Drehung 3600") << 2 << QStringLiteral("Drehung 3600");
        QTest::newRow("Breite 0") << 3 << QStringLiteral("Breite 0");
        QTest::newRow("Kommazahl") << 4 << QStringLiteral("sources[0].x");
        QTest::newRow("unbekanntes Feld") << 5 << QStringLiteral("unbekanntes Feld");
        QTest::newRow("fehlendes Feld") << 6 << QStringLiteral("«width»: fehlt");
        QTest::newRow("format_version 9") << 7 << QStringLiteral("neuer");
        QTest::newRow("format_version 0") << 8 << QStringLiteral("unbekannt");
        QTest::newRow("format_version fehlt") << 9 << QStringLiteral("format_version");
        QTest::newRow("Ausrichtung") << 10 << QStringLiteral("justify");
        QTest::newRow("Text-Eigenschaft fehlt") << 11 << QStringLiteral("sources[2].text.color");
        QTest::newRow("falsches Eigenschaftsobjekt") << 12 << QStringLiteral("«sources[0].video»: unbekanntes Feld");
        QTest::newRow("Name leer") << 13 << QStringLiteral("nicht leer");
        QTest::newRow("Text statt Zahl") << 14 << QStringLiteral("«height»");
        QTest::newRow("Kennung mit Klammern") << 15 << QStringLiteral("«id»");
        QTest::newRow("Zahl zu gross") << 16 << QStringLiteral("sources[0].y");
        QTest::newRow("Wiederholen fehlt") << 17 << QStringLiteral("«sources[1].video.loop»: fehlt");
        QTest::newRow("Wiederholen kein bool") << 18 << QStringLiteral("«sources[1].video.loop»: muss true oder false");
        QTest::newRow("Wiederholen bei Bild") << 19 << QStringLiteral("«sources[0].image.loop»: unbekanntes Feld");
    }

    void jsonRejected()
    {
        QFETCH(int, caseNumber);
        QFETCH(QString, expectedPart);
        const QString error = parseError([caseNumber](QJsonObject &o) {
            switch (caseNumber) {
            case 1: setInSource(o, 0, QStringLiteral("kind"), QStringLiteral("audio")); break;
            case 2: setInSource(o, 0, QStringLiteral("rotation"), 3600); break;
            case 3: o.insert(QStringLiteral("width"), 0); break;
            case 4: setInSource(o, 0, QStringLiteral("x"), 1.5); break;
            case 5: o.insert(QStringLiteral("token"), QStringLiteral("x")); break;
            case 6: o.remove(QStringLiteral("width")); break;
            case 7: o.insert(QStringLiteral("format_version"), 9); break;
            case 8: o.insert(QStringLiteral("format_version"), 0); break;
            case 9: o.remove(QStringLiteral("format_version")); break;
            case 10: setInText(o, QStringLiteral("align"), QStringLiteral("justify")); break;
            case 11: setInText(o, QStringLiteral("color"), QJsonValue::Undefined); break;
            case 12: {
                // Bild mit Eigenschaften unter "video" statt "image"
                QJsonArray sources = o.value(QStringLiteral("sources")).toArray();
                QJsonObject s = sources.at(0).toObject();
                s.insert(QStringLiteral("video"), s.take(QStringLiteral("image")));
                sources[0] = s;
                o.insert(QStringLiteral("sources"), sources);
                break;
            }
            case 13: o.insert(QStringLiteral("name"), QStringLiteral("")); break;
            case 14: o.insert(QStringLiteral("height"), QStringLiteral("1080")); break;
            case 15: o.insert(QStringLiteral("id"), QUuid::createUuid().toString()); break;
            case 16: setInSource(o, 0, QStringLiteral("y"), 3e9); break;
            case 17: setInKind(o, 1, QStringLiteral("video"), QStringLiteral("loop"), QJsonValue::Undefined); break;
            case 18: setInKind(o, 1, QStringLiteral("video"), QStringLiteral("loop"), QStringLiteral("ja")); break;
            case 19: setInKind(o, 0, QStringLiteral("image"), QStringLiteral("loop"), false); break;
            }
        });
        QVERIFY2(error.contains(expectedPart), qPrintable(error));
    }

    void jsonNotJson()
    {
        Overlay o;
        QString error;
        QVERIFY(!parseOverlay("{ kaputt", &o, &error));
        QVERIFY(error.contains(QStringLiteral("kein gültiges JSON")));
        QVERIFY(!parseOverlay("[1, 2]", &o, &error));
        QVERIFY(error.contains(QStringLiteral("kein JSON-Objekt")));
    }
};

QTEST_GUILESS_MAIN(TestOverlayModel)
#include "tst_overlaymodel.moc"
