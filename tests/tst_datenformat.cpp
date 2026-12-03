// Prüft das Prüfen und Umwandeln der Datenformate ohne Qt Gui (P10a, Teil B 4), mit den
// Testdaten tests/daten/formate (Overlay-Dateien im Format 1 bis 7; seit P17b-3 ist auch Format 7
// älter) in einer Kopie je Fall,
// und die Optionen --format-pruefen und --umwandeln von dss-core.

#include "dataformat.h"
#include "dataformattesting.h"
#include "datalock.h"
#include "medialibrary.h"
#include "overlayjson.h"
#include "overlaystore.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QProcess>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>

#include <sys/stat.h>

using namespace dss;

namespace {

const QString kSource = QStringLiteral(DSS_TEST_FORMAT_DIR);
const QString kFormatOne = QStringLiteral("overlays/f5bb9bc6-06f4-4762-a15b-47c37e24f82c.json");
const QString kFormatTwo = QStringLiteral("overlays/cbf17458-229b-4bd1-8449-f5548a069096.json");
const QString kFormatThree = QStringLiteral("overlays/f3ab0d90-c6d2-40d3-87a3-4251c27d5d51.json");
// P10: Format 4 mit Ausgabe aus (E-24)
const QString kFormatFour = QStringLiteral("overlays/02b9d140-0573-4e87-9958-0a74ee955363.json");
// P12b b5: Format 5 mit Lautstärke 35 und stumm (seit P16 älter, wird umgewandelt)
const QString kFormatFive = QStringLiteral("overlays/7c3e9a14-5b2d-4f8e-a6c1-3d9e0b7f2a58.json");
// P16 G1: Format 6 mit Hintergrund (hue_mode fixed, hue 30) und Chat (seit P17 älter, wird
// umgewandelt)
const QString kFormatSix = QStringLiteral("overlays/9d4f2a61-3b7e-4c58-a0e9-6c2d81f5b347.json");
// P17 G1: Format 7 mit Farbfläche und Chat mit neuen Nachrichten oben (seit P17b-3 älter, wird
// umgewandelt: nur die Nummer)
const QString kFormatSeven = QStringLiteral("overlays/e2c7a5f8-6b19-4d3e-9a40-7f1c3b8d25e6.json");
// P10b: Die Testdaten stammen von vor P10b; medien.json fehlt, media/ hat 3 Dateien.
const QString kMediaLine = QStringLiteral("medien.json (fehlt, 3 Datei(en) in media/ bekommen Ersatznamen)");
const QString kMediaJson = QStringLiteral("medien.json");

bool copyTree(const QString &from, const QString &to)
{
    QDirIterator it(from, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next();
        const QString target = to + QLatin1Char('/') + QDir(from).relativeFilePath(file);
        if (!QDir().mkpath(QFileInfo(target).path()) || !QFile::copy(file, target))
            return false;
    }
    return true;
}

// Prüfsumme jeder Datei im Ordner (ohne Sperrdatei)
QMap<QString, QByteArray> snapshot(const QString &dir)
{
    QMap<QString, QByteArray> result;
    QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next();
        if (file.endsWith(QStringLiteral(".lock")))
            continue;
        QFile f(file);
        if (f.open(QIODevice::ReadOnly))
            result.insert(QDir(dir).relativeFilePath(file),
                          QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256));
    }
    return result;
}

QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// Inhalt jeder Datei im Ordner Byte für Byte (ohne Sperrdatei)
QMap<QString, QByteArray> contents(const QString &dir)
{
    QMap<QString, QByteArray> result;
    QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next();
        if (!file.endsWith(QStringLiteral(".lock")))
            result.insert(QDir(dir).relativeFilePath(file), readAll(file));
    }
    return result;
}

ino_t inode(const QString &path)
{
    struct stat st {};
    return ::stat(QFile::encodeName(path).constData(), &st) == 0 ? st.st_ino : 0;
}

int formatVersion(const QString &path)
{
    return QJsonDocument::fromJson(readAll(path)).object().value(QStringLiteral("format_version")).toInt();
}

struct Run
{
    int exitCode = -1;
    QString out;
    QString err;
};

Run runCore(const QStringList &args)
{
    QProcess p;
    p.start(QStringLiteral(DSS_CORE_BIN), args);
    Run r;
    if (!p.waitForFinished(30000))
        return r;
    r.exitCode = p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
    r.out = QString::fromUtf8(p.readAllStandardOutput());
    r.err = QString::fromUtf8(p.readAllStandardError());
    return r;
}

} // namespace

class TestDataFormat : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<QTemporaryDir> m_temp;
    QString dataDir() const { return m_temp->path() + QStringLiteral("/daten"); }

private slots:
    void init()
    {
        m_temp = std::make_unique<QTemporaryDir>();
        QVERIFY(m_temp->isValid());
        QVERIFY(copyTree(kSource, dataDir()));
        QFile::remove(dataDir() + QStringLiteral("/LIESMICH.md"));
        // git speichert die Rechte 0600 von tokens.json nicht (frischer Klon: 0644)
        QVERIFY(QFile::setPermissions(dataDir() + QStringLiteral("/tokens.json"),
                                      QFile::ReadOwner | QFile::WriteOwner));
    }

    void cleanup() { m_temp.reset(); }

    void checkFindsOlderFiles()
    {
        const DataFormatStatus s = checkDataFormat(dataDir());
        QVERIFY(s.error.isEmpty());
        QCOMPARE(s.older, (QStringList{kFormatFour + QStringLiteral(" (Format 4)"),
                                       kFormatFive + QStringLiteral(" (Format 5)"),
                                       kFormatSix + QStringLiteral(" (Format 6)"),
                                       kFormatTwo + QStringLiteral(" (Format 2)"),
                                       kFormatSeven + QStringLiteral(" (Format 7)"),
                                       kFormatThree + QStringLiteral(" (Format 3)"),
                                       kFormatOne + QStringLiteral(" (Format 1)"), kMediaLine}));
        QVERIFY(s.newer.isEmpty());
        QVERIFY(s.unreadable.isEmpty());
        QVERIFY(s.needsConversion());
    }

    void convertKeepsContent()
    {
        // Was das Programm aus den alten Dateien liest, muss nach dem Umwandeln gleich sein.
        QMap<QString, QByteArray> before;
        for (const QString &f : {kFormatOne, kFormatTwo, kFormatThree, kFormatFour, kFormatFive, kFormatSix,
                                 kFormatSeven}) {
            Overlay o;
            QString error;
            QVERIFY2(parseOverlay(readAll(dataDir() + QLatin1Char('/') + f), &o, &error), qPrintable(error));
            before.insert(f, serializeOverlay(o));
        }
        const QMap<QString, QByteArray> filesBefore = snapshot(dataDir());

        QStringList converted;
        QString error;
        QVERIFY2(convertDataFormat(dataDir(), &converted, &error), qPrintable(error));
        QCOMPARE(converted.size(), 8);
        QCOMPARE(converted.last(), kMediaLine);
        for (const QString &f : {kFormatOne, kFormatTwo, kFormatThree, kFormatFour, kFormatFive, kFormatSix,
                                 kFormatSeven}) {
            QCOMPARE(readAll(dataDir() + QLatin1Char('/') + f), before.value(f));
            QCOMPARE(formatVersion(dataDir() + QLatin1Char('/') + f), 8);
        }
        // Format 5 (P16) und 7 (P17b-3): nur die Nummer ändert sich (Format 5 hat keinen Chat und
        // keinen Hintergrund, Format 7 keinen Hintergrund)
        for (const QString &f : {kFormatFive, kFormatSeven}) {
            QJsonObject json = QJsonDocument::fromJson(readAll(kSource + QLatin1Char('/') + f)).object();
            json.insert(QStringLiteral("format_version"), 8);
            QCOMPARE(QJsonDocument::fromJson(readAll(dataDir() + QLatin1Char('/') + f)).object(), json);
        }
        // Format 6 (P17): Nummer und chat.newest_at = bottom; P17b-3: background ohne hue_mode und
        // hue; sonst Feld für Feld gleich
        QJsonObject sixJson = QJsonDocument::fromJson(readAll(kSource + QLatin1Char('/') + kFormatSix)).object();
        sixJson.insert(QStringLiteral("format_version"), 8);
        QJsonArray sixSources = sixJson.value(QStringLiteral("sources")).toArray();
        QJsonObject sixBackground = sixSources.at(0).toObject();
        QJsonObject sixBackgroundProps = sixBackground.value(QStringLiteral("background")).toObject();
        QCOMPARE(sixBackgroundProps.value(QStringLiteral("hue_mode")), QJsonValue(QStringLiteral("fixed")));
        sixBackgroundProps.remove(QStringLiteral("hue_mode"));
        sixBackgroundProps.remove(QStringLiteral("hue"));
        sixBackground.insert(QStringLiteral("background"), sixBackgroundProps);
        sixSources.replace(0, sixBackground);
        QJsonObject sixChat = sixSources.at(1).toObject();
        QJsonObject sixChatProps = sixChat.value(QStringLiteral("chat")).toObject();
        sixChatProps.insert(QStringLiteral("newest_at"), QStringLiteral("bottom"));
        sixChat.insert(QStringLiteral("chat"), sixChatProps);
        sixSources.replace(1, sixChat);
        sixJson.insert(QStringLiteral("sources"), sixSources);
        QCOMPARE(QJsonDocument::fromJson(readAll(dataDir() + QLatin1Char('/') + kFormatSix)).object(), sixJson);
        // Ausgabe (P10): Format 1 bis 3 ein, Format 4 wie gespeichert (aus), Format 5 bis 7 ein
        for (const QString &f : {kFormatOne, kFormatTwo, kFormatThree, kFormatFour, kFormatFive, kFormatSix,
                                 kFormatSeven}) {
            const QJsonObject o = QJsonDocument::fromJson(readAll(dataDir() + QLatin1Char('/') + f)).object();
            QCOMPARE(o.value(QStringLiteral("output")), QJsonValue(f != kFormatFour));
        }
        // Lautstärke (P12b b5): Videos aus Format 1 und 2 mit 100 und nicht stumm, Format 5 wie
        // gespeichert (35, stumm)
        for (const QString &f : {kFormatOne, kFormatTwo, kFormatFive}) {
            const QJsonArray sources = QJsonDocument::fromJson(readAll(dataDir() + QLatin1Char('/') + f))
                                           .object().value(QStringLiteral("sources")).toArray();
            int videos = 0;
            for (const QJsonValue &s : sources) {
                const QJsonObject video = s.toObject().value(QStringLiteral("video")).toObject();
                if (video.isEmpty())
                    continue;
                ++videos;
                QCOMPARE(video.value(QStringLiteral("volume")), QJsonValue(f == kFormatFive ? 35 : 100));
                QCOMPARE(video.value(QStringLiteral("muted")), QJsonValue(f == kFormatFive));
            }
            QVERIFY2(videos > 0, qPrintable(f));
        }
        // Alles andere unverändert: Liste, Token, Medien; dazu medien.json (P10b)
        const QMap<QString, QByteArray> filesAfter = snapshot(dataDir());
        QStringList expectedKeys = filesBefore.keys();
        expectedKeys.append(kMediaJson);
        expectedKeys.sort();
        QCOMPARE(filesAfter.keys(), expectedKeys);
        for (const QString &f : filesBefore.keys()) {
            if (f != kFormatOne && f != kFormatTwo && f != kFormatThree && f != kFormatFour
                && f != kFormatFive && f != kFormatSix && f != kFormatSeven)
                QVERIFY2(filesAfter.value(f) == filesBefore.value(f), qPrintable(f));
        }
        QVERIFY(filesAfter.contains(kFormatSeven));
        QVERIFY(!checkDataFormat(dataDir()).needsConversion());
        // medien.json: alle drei Dateien mit Ersatznamen aus Typ und Datum der Datei (Teil A 1)
        MediaLibrary library;
        QVERIFY2(parseMediaLibrary(readAll(dataDir() + QStringLiteral("/medien.json")), &library, &error),
                 qPrintable(error));
        QCOMPARE(library.files.size(), 3);
        QVERIFY(library.folders.isEmpty());
        QList<MediaEntry> videos;
        for (const MediaEntry &e : library.files) {
            const QDate date = QFileInfo(dataDir() + QLatin1Char('/') + e.file).lastModified().date();
            QVERIFY2(e.name.startsWith(mediaKindName(*mediaKindOf(e.file)) + QStringLiteral(" vom ")
                                       + date.toString(Qt::ISODate)),
                     qPrintable(e.name));
            QVERIFY(e.folder.isNull());
            if (mediaKindOf(e.file) == MediaKind::Video)
                videos.append(e);
        }
        // Zwei Videos vom selben Tag: das spätere (oder bei gleicher Zeit nach Verweis) mit « (2)»
        QCOMPARE(videos.size(), 2);
        const QDate videoDate = QFileInfo(dataDir() + QLatin1Char('/') + videos.at(0).file).lastModified().date();
        if (QFileInfo(dataDir() + QLatin1Char('/') + videos.at(1).file).lastModified().date() == videoDate) {
            const QString base = substituteMediaName(MediaKind::Video, videoDate);
            QCOMPARE((QSet<QString>{videos.at(0).name, videos.at(1).name}),
                     (QSet<QString>{base, base + QStringLiteral(" (2)")}));
        }

        // Das Programm lädt alles ohne Fehler (nur die absichtlich fehlende Schrift als Warnung,
        // je eine in format-drei, format-vier, format-sechs und format-sieben)
        OverlayStore store(dataDir());
        QVERIFY2(store.load(&error, OverlayStore::LoadMode::ReadOnly), qPrintable(error));
        QCOMPARE(store.overlays().size(), 7);
        QVERIFY2(store.loadErrors().isEmpty(), qPrintable(store.loadErrors().join(QLatin1Char('\n'))));
        QCOMPARE(store.loadWarnings().size(), 4);
        // format-sechs (P16): Hintergrund und Chat wie in der Datei
        const Overlay *six = store.overlay(QUuid::fromString(QStringLiteral("9d4f2a61-3b7e-4c58-a0e9-6c2d81f5b347")));
        QVERIFY(six);
        QCOMPARE(six->sources.size(), 2);
        QCOMPARE(six->sources[0].kind, SourceKind::Background);
        QCOMPARE(six->sources[0].background.saturation, 120); // P17b-3: hue_mode und hue verworfen
        QCOMPARE(six->sources[0].background.glow, 35);
        QCOMPARE(six->sources[0].background.barHeight, 16);
        QCOMPARE(six->sources[1].kind, SourceKind::Chat);
        QCOMPARE(six->sources[1].chat.platforms, ChatPlatforms::Twitch);
        QCOMPARE(six->sources[1].chat.fontSize, 30);
        QCOMPARE(six->sources[1].chat.maxMessages, 12);
        QCOMPARE(six->sources[1].chat.fadeAfterS, 0);
        QCOMPARE(six->sources[1].chat.platformIcon, false);
        QCOMPARE(six->sources[1].chat.newestAt, ChatNewestAt::Bottom); // P17: aus Format 6
        // format-sieben (P17): Farbfläche und Chat wie in der Datei
        const Overlay *seven = store.overlay(QUuid::fromString(QStringLiteral("e2c7a5f8-6b19-4d3e-9a40-7f1c3b8d25e6")));
        QVERIFY(seven);
        QCOMPARE(seven->sources.size(), 2);
        QCOMPARE(seven->sources[0].kind, SourceKind::ColorArea);
        QCOMPARE(seven->sources[0].colorArea.shape, ColorAreaShape::Frame);
        QCOMPARE(seven->sources[0].colorArea.border, 20);
        QCOMPARE(seven->sources[0].colorArea.radius, 0);
        QCOMPARE(seven->sources[0].colorArea.glow, true);
        QCOMPARE(seven->sources[1].kind, SourceKind::Chat);
        QCOMPARE(seven->sources[1].chat.newestAt, ChatNewestAt::Top);
        QCOMPARE(seven->sources[1].chat.maxMessages, 8);

        // Ein zweites Mal: nichts zu tun
        QVERIFY(convertDataFormat(dataDir(), &converted, &error));
        QVERIFY(converted.isEmpty());
        QCOMPARE(snapshot(dataDir()), filesAfter);
    }

    void newerFormatChangesNothing()
    {
        QString path = dataDir() + QLatin1Char('/') + kFormatSeven;
        QByteArray data = readAll(path);
        data.replace("\"format_version\": 7", "\"format_version\": 9");
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write(data) == data.size());
        f.close();
        const DataFormatStatus s = checkDataFormat(dataDir());
        QCOMPARE(s.newer, QStringList{kFormatSeven + QStringLiteral(" (Format 9)")});
        const QMap<QString, QByteArray> before = snapshot(dataDir());
        QStringList converted;
        QString error;
        QVERIFY(!convertDataFormat(dataDir(), &converted, &error));
        QVERIFY2(error.contains(QStringLiteral("neueres Format")), qPrintable(error));
        QVERIFY(converted.isEmpty());
        QCOMPARE(snapshot(dataDir()), before);
    }

    void lockedChangesNothing()
    {
        DataLock lock(dataDir());
        QString error;
        QVERIFY(lock.tryLock(&error));
        const QMap<QString, QByteArray> before = snapshot(dataDir());
        QStringList converted;
        QVERIFY(!convertDataFormat(dataDir(), &converted, &error));
        QVERIFY2(error.startsWith(QStringLiteral("Datenordner gesperrt")), qPrintable(error));
        QCOMPARE(snapshot(dataDir()), before);
    }

    void unreadableFileStays()
    {
        const QString broken = dataDir() + QStringLiteral("/overlays/00000000-0000-0000-0000-000000000001.json");
        QFile f(broken);
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write("{ kaputt") > 0);
        f.close();
        const DataFormatStatus s = checkDataFormat(dataDir());
        QCOMPARE(s.unreadable.size(), 1);
        QVERIFY(s.unreadable.first().startsWith(QStringLiteral("overlays/00000000-")));
        QStringList converted;
        QString error;
        QVERIFY2(convertDataFormat(dataDir(), &converted, &error), qPrintable(error));
        QCOMPARE(converted.size(), 8);
        QCOMPARE(readAll(broken), QByteArray("{ kaputt"));
    }

    // P10-vor, Punkt 70: Scheitert das Schreiben der n-ten Datei, sind danach alle Dateien
    // Byte für Byte wie vorher (die schon geschriebenen zurückgeschrieben).
    void failedWriteRestoresFiles_data()
    {
        QTest::addColumn<int>("failAt");
        QTest::newRow("erste Datei") << 1;
        QTest::newRow("zweite Datei") << 2;
        QTest::newRow("medien.json") << 8; // P10b: zuletzt; die Overlays werden zurückgeschrieben
    }

    void failedWriteRestoresFiles()
    {
        QFETCH(int, failAt);
        const QMap<QString, QByteArray> before = contents(dataDir());
        QCOMPARE(checkDataFormat(dataDir()).older.size(), 8);
        // Erste umzuwandelnde Datei (older ist nach Name sortiert: Format 4 vor Format 2 und 1)
        const QString first = dataDir() + QLatin1Char('/') + kFormatFour;
        const ino_t firstInode = inode(first);
        testing::setConvertFailWriteAt(failAt);
        QStringList converted;
        QString error;
        const bool ok = convertDataFormat(dataDir(), &converted, &error);
        testing::setConvertFailWriteAt(0);
        QVERIFY(!ok);
        QVERIFY2(error.contains(QStringLiteral("Testfehler")), qPrintable(error));
        QVERIFY2(!error.contains(QStringLiteral("nicht zurückgeschrieben")), qPrintable(error));
        QVERIFY(converted.isEmpty());
        const QMap<QString, QByteArray> after = contents(dataDir());
        QCOMPARE(after.keys(), before.keys());
        for (auto it = before.cbegin(); it != before.cend(); ++it)
            QVERIFY2(after.value(it.key()) == it.value(), qPrintable(it.key()));
        // Beim Fehler an der zweiten Datei wurde die erste geschrieben und zurückgeschrieben
        // (QSaveFile benennt um: neue Inode), an der ersten gar nichts.
        if (failAt >= 2)
            QVERIFY(inode(first) != firstInode);
        else
            QCOMPARE(inode(first), firstInode);
        // Gegenprobe: Beim zweiten Mal (ohne Testfehler) wurde die erste Datei wirklich
        // geschrieben und danach zurückgeschrieben; ohne Testmöglichkeit gelingt das Umwandeln.
        QVERIFY2(convertDataFormat(dataDir(), &converted, &error), qPrintable(error));
        QCOMPARE(converted.size(), 8);
        QVERIFY(contents(dataDir()) != before);
    }

    // P10b: medien.json gültig, ungültig, neuer; ohne Dateien in media/ nichts umzuwandeln
    void mediaLibraryFormat()
    {
        QString error;
        QStringList converted;
        // Leeres media/: keine medien.json nötig
        QDir media(dataDir() + QStringLiteral("/media"));
        for (const QString &f : media.entryList(QDir::Files))
            QVERIFY(media.remove(f));
        DataFormatStatus s = checkDataFormat(dataDir());
        QVERIFY(!s.older.contains(kMediaLine));
        QCOMPARE(s.older.size(), 7);
        QVERIFY2(convertDataFormat(dataDir(), &converted, &error), qPrintable(error));
        QVERIFY(!QFile::exists(dataDir() + QStringLiteral("/medien.json")));
        QVERIFY(!checkDataFormat(dataDir()).needsConversion());

        // Ungültig: nicht lesbar gemeldet, Umwandeln lässt sie, wie sie ist
        const QString path = dataDir() + QStringLiteral("/medien.json");
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write("{\"format_version\": 1, \"files\": 3}") > 0);
        f.close();
        s = checkDataFormat(dataDir());
        QCOMPARE(s.unreadable.size(), 1);
        QVERIFY2(s.unreadable.first().startsWith(QStringLiteral("medien.json: ")), qPrintable(s.unreadable.first()));
        QVERIFY(!s.needsConversion());
        // Neuer als dieses Programm
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate)
                && f.write("{\"format_version\": 2, \"folders\": [], \"files\": []}") > 0);
        f.close();
        s = checkDataFormat(dataDir());
        QCOMPARE(s.newer, QStringList{QStringLiteral("medien.json (Format 2)")});
        QVERIFY(!convertDataFormat(dataDir(), &converted, &error));
    }

    void missingDataDir()
    {
        const DataFormatStatus s = checkDataFormat(m_temp->path() + QStringLiteral("/fehlt"));
        QVERIFY(s.error.contains(QStringLiteral("fehlt")));
        QStringList converted;
        QString error;
        QVERIFY(!convertDataFormat(m_temp->path() + QStringLiteral("/fehlt"), &converted, &error));
        QVERIFY(!QDir(m_temp->path() + QStringLiteral("/fehlt")).exists());
    }

    // Die Optionen von dss-core, wie scripts/installieren.sh sie aufruft
    void coreOptions()
    {
        const QStringList dir{QStringLiteral("--datenordner"), dataDir()};
        Run r = runCore(dir + QStringList{QStringLiteral("--format-pruefen")});
        QCOMPARE(r.exitCode, 4);
        QVERIFY2(r.out.contains(kFormatOne + QStringLiteral(" (Format 1)")), qPrintable(r.out));

        {
            DataLock lock(dataDir());
            QString error;
            QVERIFY(lock.tryLock(&error));
            r = runCore(dir + QStringList{QStringLiteral("--umwandeln")});
            QCOMPARE(r.exitCode, 3);
            QVERIFY2(r.err.contains(QStringLiteral("Dateien unverändert")), qPrintable(r.err));
        }
        r = runCore(dir + QStringList{QStringLiteral("--umwandeln")});
        QCOMPARE(r.exitCode, 0);
        QVERIFY2(r.out.contains(QStringLiteral("8 Dateien umgewandelt")), qPrintable(r.out));
        QVERIFY2(r.out.contains(kMediaLine), qPrintable(r.out));
        r = runCore(dir + QStringList{QStringLiteral("--format-pruefen")});
        QCOMPARE(r.exitCode, 0);
        QVERIFY2(r.out.startsWith(QStringLiteral("Format aktuell")), qPrintable(r.out));

        const QString path = dataDir() + QLatin1Char('/') + kFormatSeven;
        QByteArray data = readAll(path);
        data.replace("\"format_version\": 8", "\"format_version\": 9");
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write(data) == data.size());
        f.close();
        r = runCore(dir + QStringList{QStringLiteral("--format-pruefen")});
        QCOMPARE(r.exitCode, 5);
        QVERIFY2(r.err.contains(kFormatSeven + QStringLiteral(" (Format 9)")), qPrintable(r.err));

        r = runCore({QStringLiteral("--datenordner"), m_temp->path() + QStringLiteral("/fehlt"),
                     QStringLiteral("--format-pruefen")});
        QCOMPARE(r.exitCode, 1);
    }
};

QTEST_GUILESS_MAIN(TestDataFormat)
#include "tst_datenformat.moc"
