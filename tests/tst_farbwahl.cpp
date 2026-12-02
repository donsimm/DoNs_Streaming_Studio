// P16 B5: Abstimmung über die Farbe des Hintergrunds ohne Qt Gui (CLAUDE.md Regel 9, Plan Abschnitt
// 5.3). Die Uhr ist ersetzbar: jede Abfrage bekommt ihren Zeitpunkt, der Test stellt ihn von Hand
// weiter. Erwartete Werte von Hand gerechnet (Halbwertszeit, Bögen auf dem Farbkreis).

#include "colorvote.h"
#include "dataformat.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>

#include <cmath>
#include <functional>

using namespace dss;

namespace {

const QDateTime kStart(QDate(2026, 12, 1), QTime(12, 0), QTimeZone::UTC);

QDateTime minutes(double m)
{
    return kStart.addMSecs(qint64(m * 60000));
}

bool near(double actual, double expected, double tolerance = 1e-9)
{
    return std::abs(actual - expected) <= tolerance;
}

#define COMPARE_NEAR(actual, expected)                                                                    \
    QVERIFY2(near((actual), (expected)),                                                                  \
             qPrintable(QStringLiteral("erhalten %1, erwartet %2").arg(actual, 0, 'g', 12).arg(expected)))

// Zählt cost auf color mit einer neuen Kennung
void add(ColorVote &vote, VoteColor color, qint64 cost, const QDateTime &at)
{
    static int next = 0;
    QCOMPARE(vote.addRedemption(QStringLiteral("r%1").arg(++next), color, cost, at), ColorVote::AddResult::Counted);
}

QJsonObject validRoot()
{
    ColorVoteData data;
    data.weights[int(VoteColor::Red)] = {250, kStart};
    data.rewards.insert(VoteColor::Red, {QStringLiteral("rot-1"), RewardOrigin::Studio});
    data.rewards.insert(VoteColor::Blue, {QStringLiteral("blau-1"), RewardOrigin::Foreign});
    data.counted = {QStringLiteral("e1")};
    data.hue = 25;
    return QJsonDocument::fromJson(serializeColorVote(data)).object();
}

} // namespace

class TestColorVote : public QObject
{
    Q_OBJECT

private slots:
    void colorTable()
    {
        const QStringList keys{"red", "orange", "green", "turquoise", "blue", "violet"};
        const QStringList names{"Rot", "Orange", "Grün", "Türkis", "Blau", "Violett"};
        const QList<double> hues{25, 60, 145, 195, 255, 305};
        for (int i = 0; i < kVoteColorCount; ++i) {
            QCOMPARE(voteColorKey(kVoteColors[i]), keys[i]);
            QCOMPARE(voteColorName(kVoteColors[i]), names[i]);
            QCOMPARE(voteColorHue(kVoteColors[i]), hues[i]);
            QCOMPARE(voteColorFromKey(keys[i]), kVoteColors[i]);
        }
        QVERIFY(!voteColorFromKey(QStringLiteral("yellow")));
    }

    void halfLife()
    {
        ColorVote vote;
        QCOMPARE(vote.halfLifeMinutes(), 30);
        add(vote, VoteColor::Red, 250, kStart);
        COMPARE_NEAR(vote.weight(VoteColor::Red, kStart), 250);
        COMPARE_NEAR(vote.weight(VoteColor::Red, minutes(30)), 125);
        COMPARE_NEAR(vote.weight(VoteColor::Red, minutes(60)), 62.5);
        COMPARE_NEAR(vote.weight(VoteColor::Red, minutes(15)), 250 / std::sqrt(2.0));
        // Uhr zurückgestellt: das Gewicht wächst nicht
        COMPARE_NEAR(vote.weight(VoteColor::Red, minutes(-30)), 250);

        // Die Halbwertszeit gilt für das ganze Alter, auch rückwirkend
        vote.setHalfLifeMinutes(60);
        COMPARE_NEAR(vote.weight(VoteColor::Red, minutes(60)), 125);
        vote.setHalfLifeMinutes(0);
        QCOMPARE(vote.halfLifeMinutes(), 1);
        vote.setHalfLifeMinutes(5000);
        QCOMPARE(vote.halfLifeMinutes(), 1440);
    }

    void weightsAddUp()
    {
        ColorVote vote;
        add(vote, VoteColor::Green, 250, kStart);
        add(vote, VoteColor::Green, 250, minutes(30));
        COMPARE_NEAR(vote.weight(VoteColor::Green, minutes(30)), 375);
        QCOMPARE(vote.data().weights[int(VoteColor::Green)].at, minutes(30));
        COMPARE_NEAR(vote.weight(VoteColor::Green, minutes(60)), 187.5);

        // Nachholen beim Start: ältere Einlösung zählt verblasst, at bleibt die letzte
        ColorVote late;
        add(late, VoteColor::Blue, 250, minutes(30));
        add(late, VoteColor::Blue, 250, kStart);
        COMPARE_NEAR(late.weight(VoteColor::Blue, minutes(30)), 375);
        QCOMPARE(late.data().weights[int(VoteColor::Blue)].at, minutes(30));
    }

    void peakWithNeighbours_data()
    {
        QTest::addColumn<QList<qint64>>("costs"); // Rot, Orange, Grün, Türkis, Blau, Violett
        QTest::addColumn<double>("hue");
        QTest::newRow("nur Rot") << QList<qint64>{300, 0, 0, 0, 0, 0} << 25.0;
        QTest::newRow("Rot mit Orange") << QList<qint64>{300, 100, 0, 0, 0, 0} << 25.0 + 35.0 * 100 / 400;
        QTest::newRow("Rot mit Violett") << QList<qint64>{300, 0, 0, 0, 0, 100} << 25.0 - 80.0 * 100 / 400;
        // Rot gegen Türkis: kein Gelbgrün, Türkis ist kein Nachbar
        QTest::newRow("Rot gegen Türkis") << QList<qint64>{300, 0, 0, 200, 0, 0} << 25.0;
        QTest::newRow("über 0 Grad") << QList<qint64>{300, 0, 0, 0, 0, 299} << 360 + 25.0 - 80.0 * 299 / 599;
        QTest::newRow("Violett mit Rot") << QList<qint64>{100, 0, 0, 0, 0, 400} << 305.0 + 80.0 * 100 / 500;
        QTest::newRow("Grün mit beiden") << QList<qint64>{0, 100, 200, 100, 0, 0}
                                         << 145.0 + (100 * -85.0 + 100 * 50.0) / 400;
    }

    void peakWithNeighbours()
    {
        QFETCH(QList<qint64>, costs);
        QFETCH(double, hue);
        ColorVote vote;
        for (int i = 0; i < kVoteColorCount; ++i) {
            if (costs[i] > 0)
                add(vote, kVoteColors[i], costs[i], kStart);
        }
        const std::optional<double> target = vote.targetHue(minutes(10));
        QVERIFY(target);
        COMPARE_NEAR(*target, hue);
    }

    void tie()
    {
        // Gleich viel zur selben Zeit: die erste Farbe der Liste
        ColorVote same;
        add(same, VoteColor::Blue, 250, kStart);
        add(same, VoteColor::Red, 250, kStart);
        COMPARE_NEAR(*same.targetHue(kStart), 25);

        // Gleich viel nach dem Verblassen: die Farbe, die zuletzt Punkte bekam
        ColorVoteData data;
        data.weights[int(VoteColor::Red)] = {250, kStart};
        data.weights[int(VoteColor::Blue)] = {125, minutes(30)};
        ColorVote vote;
        vote.setData(data);
        COMPARE_NEAR(vote.weight(VoteColor::Red, minutes(40)), vote.weight(VoteColor::Blue, minutes(40)));
        COMPARE_NEAR(*vote.targetHue(minutes(40)), 255);

        data.weights[int(VoteColor::Red)] = {125, minutes(30)};
        data.weights[int(VoteColor::Blue)] = {250, kStart};
        vote.setData(data);
        COMPARE_NEAR(*vote.targetHue(minutes(40)), 25);
    }

    void withoutWeight()
    {
        ColorVote vote;
        QVERIFY(!vote.targetHue(kStart));
        QVERIFY(!vote.update(kStart));
        QVERIFY(!vote.data().hue);
        QVERIFY(!vote.changed());

        add(vote, VoteColor::Turquoise, 250, kStart);
        QVERIFY(vote.update(kStart));
        QCOMPARE(vote.data().hue, 195.0);
        // Nach acht Halbwertszeiten unter 1 Punkt: das letzte Ziel bleibt
        QVERIFY(vote.weight(VoteColor::Turquoise, minutes(240)) < kColorVoteMinWeight);
        QVERIFY(!vote.targetHue(minutes(240)));
        QVERIFY(!vote.update(minutes(240)));
        QCOMPARE(vote.data().hue, 195.0);
    }

    void minimumChange()
    {
        ColorVote vote;
        add(vote, VoteColor::Red, 300, kStart);
        QVERIFY(vote.update(kStart));
        QCOMPARE(vote.data().hue, 25.0);
        // 35 · 1 / 301 ≈ 0,12 Grad: kein neuer Übergang
        add(vote, VoteColor::Orange, 1, kStart);
        QVERIFY(!vote.update(kStart));
        QCOMPARE(vote.data().hue, 25.0);
        // 35 · 21 / 321 ≈ 2,29 Grad: neues Ziel
        add(vote, VoteColor::Orange, 20, kStart);
        QVERIFY(vote.update(kStart));
        COMPARE_NEAR(*vote.data().hue, 25.0 + 35.0 * 21 / 321);
        // Jede Minute neu rechnen: Verblassen allein ändert das Verhältnis nicht
        for (int m = 1; m <= 60; ++m)
            QVERIFY(!vote.update(minutes(m)));
    }

    void duplicateRedemption()
    {
        ColorVote vote;
        QCOMPARE(vote.addRedemption(QStringLiteral("a"), VoteColor::Blue, 250, kStart), ColorVote::AddResult::Counted);
        QVERIFY(vote.changed());
        vote.clearChanged();
        QCOMPARE(vote.addRedemption(QStringLiteral("a"), VoteColor::Blue, 250, minutes(1)),
                 ColorVote::AddResult::Duplicate);
        QCOMPARE(vote.addRedemption(QStringLiteral("a"), VoteColor::Red, 250, minutes(1)),
                 ColorVote::AddResult::Duplicate);
        QVERIFY(!vote.changed());
        COMPARE_NEAR(vote.weight(VoteColor::Blue, kStart), 250);
        COMPARE_NEAR(vote.weight(VoteColor::Red, kStart), 0);

        QCOMPARE(vote.addRedemption(QString(), VoteColor::Blue, 250, kStart), ColorVote::AddResult::Invalid);
        QCOMPARE(vote.addRedemption(QStringLiteral("b"), VoteColor::Blue, 0, kStart), ColorVote::AddResult::Invalid);
        QCOMPARE(vote.addRedemption(QStringLiteral("b"), VoteColor::Blue, 250, QDateTime()),
                 ColorVote::AddResult::Invalid);
        QVERIFY(!vote.isCounted(QStringLiteral("b")));
    }

    void countedLimit()
    {
        ColorVote vote;
        for (int i = 0; i <= kColorVoteCountedMax; ++i)
            vote.addRedemption(QStringLiteral("id%1").arg(i), VoteColor::Green, 1, kStart);
        QCOMPARE(vote.data().counted.size(), kColorVoteCountedMax);
        QCOMPARE(vote.data().counted.first(), QStringLiteral("id1"));
        QVERIFY(!vote.isCounted(QStringLiteral("id0")));
        QCOMPARE(vote.addRedemption(QStringLiteral("id500"), VoteColor::Green, 1, kStart),
                 ColorVote::AddResult::Duplicate);
    }

    void rewards()
    {
        ColorVote vote;
        QVERIFY(!vote.colorForReward(QStringLiteral("x")));
        vote.setReward(VoteColor::Violet, {QStringLiteral("x"), RewardOrigin::Foreign});
        QVERIFY(vote.changed());
        QCOMPARE(vote.colorForReward(QStringLiteral("x")), VoteColor::Violet);
        QVERIFY(!vote.colorForReward(QString()));
        vote.clearChanged();
        vote.setReward(VoteColor::Violet, {QStringLiteral("x"), RewardOrigin::Foreign});
        QVERIFY(!vote.changed());
    }

    void restart()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QString::fromLatin1(kColorVoteFileName));
        QString error;

        ColorVote first;
        QCOMPARE(first.load(path, &error), ColorVote::LoadResult::Missing);
        add(first, VoteColor::Orange, 250, kStart);
        QVERIFY(first.addRedemption(QStringLiteral("doppelt"), VoteColor::Blue, 100, minutes(5))
                == ColorVote::AddResult::Counted);
        first.setReward(VoteColor::Orange, {QStringLiteral("o-1"), RewardOrigin::Studio});
        QVERIFY(first.update(minutes(5)));
        QVERIFY(first.save(path, &error));
        QVERIFY(!first.changed());

        ColorVote second;
        QCOMPARE(second.load(path, &error), ColorVote::LoadResult::Loaded);
        QCOMPARE(second.data(), first.data());
        COMPARE_NEAR(second.weight(VoteColor::Orange, minutes(30)), 125);
        COMPARE_NEAR(*second.targetHue(minutes(35)), *first.targetHue(minutes(35)));
        QCOMPARE(second.colorForReward(QStringLiteral("o-1")), VoteColor::Orange);
        QCOMPARE(second.addRedemption(QStringLiteral("doppelt"), VoteColor::Blue, 100, minutes(40)),
                 ColorVote::AddResult::Duplicate);
        // Gleiche Datei nach dem Lesen und Schreiben (keine Zuschauernamen, nichts geht verloren)
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), serializeColorVote(second.data()));
    }

    void validFile()
    {
        ColorVoteData data;
        QString error;
        QVERIFY2(parseColorVote(QJsonDocument(validRoot()).toJson(), &data, &error), qPrintable(error));
        QCOMPARE(data.rewards.value(VoteColor::Blue).origin, RewardOrigin::Foreign);
        QCOMPARE(data.weights[int(VoteColor::Red)].at, kStart);
        QVERIFY(!data.weights[int(VoteColor::Green)].at.isValid());
    }

    void invalidFile_data()
    {
        QTest::addColumn<QByteArray>("bytes");
        QTest::addColumn<QString>("field");
        const auto with = [](const std::function<void(QJsonObject &)> &change) {
            QJsonObject root = validRoot();
            change(root);
            return QJsonDocument(root).toJson();
        };
        const auto color = [](QJsonObject &root, const QString &key, const QString &field, const QJsonValue &value) {
            QJsonObject colors = root.value("colors").toObject();
            QJsonObject c = colors.value(key).toObject();
            c.insert(field, value);
            colors.insert(key, c);
            root.insert("colors", colors);
        };
        QTest::newRow("kein JSON") << QByteArray("{") << QString();
        QTest::newRow("Liste") << QByteArray("[]") << QString();
        QTest::newRow("Version 2") << with([](QJsonObject &r) { r.insert("format_version", 2); }) << QString();
        QTest::newRow("Version fehlt") << with([](QJsonObject &r) { r.remove("format_version"); })
                                       << QStringLiteral("format_version");
        QTest::newRow("unbekanntes Feld") << with([](QJsonObject &r) { r.insert("viewers", QJsonArray{"anna"}); })
                                          << QStringLiteral("viewers");
        QTest::newRow("hue fehlt") << with([](QJsonObject &r) { r.remove("hue"); }) << QStringLiteral("hue");
        QTest::newRow("Farbe fehlt") << with([](QJsonObject &r) {
            QJsonObject colors = r.value("colors").toObject();
            colors.remove("green");
            r.insert("colors", colors);
        }) << QStringLiteral("colors.green");
        QTest::newRow("Farbe unbekannt") << with([&](QJsonObject &r) { color(r, "yellow", "weight", 0); })
                                         << QStringLiteral("colors.yellow");
        QTest::newRow("Gewicht negativ") << with([&](QJsonObject &r) { color(r, "red", "weight", -1); })
                                         << QStringLiteral("colors.red.weight");
        QTest::newRow("Gewicht Text") << with([&](QJsonObject &r) { color(r, "red", "weight", "250"); })
                                      << QStringLiteral("colors.red.weight");
        QTest::newRow("at kein Zeitpunkt") << with([&](QJsonObject &r) { color(r, "red", "at", "gestern"); })
                                           << QStringLiteral("colors.red.at");
        QTest::newRow("at null mit Gewicht") << with([&](QJsonObject &r) { color(r, "red", "at", QJsonValue()); })
                                             << QStringLiteral("colors.red.at");
        QTest::newRow("Belohnung unbekannte Farbe") << with([](QJsonObject &r) {
            QJsonObject rewards = r.value("reward_ids").toObject();
            rewards.insert("yellow", QJsonObject{{"id", "g"}, {"origin", "studio"}});
            r.insert("reward_ids", rewards);
        }) << QStringLiteral("reward_ids.yellow");
        QTest::newRow("Belohnung Herkunft") << with([](QJsonObject &r) {
            QJsonObject rewards = r.value("reward_ids").toObject();
            rewards.insert("red", QJsonObject{{"id", "rot-1"}, {"origin", "twitch"}});
            r.insert("reward_ids", rewards);
        }) << QStringLiteral("reward_ids.red.origin");
        QTest::newRow("Belohnung doppelt") << with([](QJsonObject &r) {
            QJsonObject rewards = r.value("reward_ids").toObject();
            rewards.insert("green", QJsonObject{{"id", "rot-1"}, {"origin", "studio"}});
            r.insert("reward_ids", rewards);
        }) << QStringLiteral(".id");
        QTest::newRow("counted doppelt") << with([](QJsonObject &r) { r.insert("counted", QJsonArray{"a", "a"}); })
                                         << QStringLiteral("counted");
        QTest::newRow("counted leer") << with([](QJsonObject &r) { r.insert("counted", QJsonArray{""}); })
                                      << QStringLiteral("counted");
        QTest::newRow("counted zu lang") << with([](QJsonObject &r) {
            QJsonArray ids;
            for (int i = 0; i <= kColorVoteCountedMax; ++i)
                ids.append(QStringLiteral("id%1").arg(i));
            r.insert("counted", ids);
        }) << QStringLiteral("counted");
        QTest::newRow("hue 360") << with([](QJsonObject &r) { r.insert("hue", 360); }) << QStringLiteral("hue");
        QTest::newRow("hue Text") << with([](QJsonObject &r) { r.insert("hue", "25"); }) << QStringLiteral("hue");
    }

    // Ungültige Datei: melden, nicht überschreiben, mit leerem Stand weiter (wie liste.json)
    void invalidFile()
    {
        QFETCH(QByteArray, bytes);
        QFETCH(QString, field);

        ColorVoteData data;
        QString error;
        QVERIFY(!parseColorVote(bytes, &data, &error));
        QVERIFY(!error.isEmpty());
        if (!field.isEmpty())
            QVERIFY2(error.contains(field), qPrintable(error));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QString::fromLatin1(kColorVoteFileName));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(bytes);
        file.close();

        ColorVote vote;
        error.clear();
        QCOMPARE(vote.load(path, &error), ColorVote::LoadResult::Invalid);
        QVERIFY(error.contains(path));
        QVERIFY(vote.fileInvalid());
        QCOMPARE(vote.data(), ColorVoteData());
        // Weiter mit leerem Stand: zählen geht, speichern nicht
        add(vote, VoteColor::Red, 250, kStart);
        QVERIFY(vote.update(kStart));
        error.clear();
        QVERIFY(!vote.save(path, &error));
        QVERIFY(error.contains(QStringLiteral("nicht überschrieben")));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), bytes);
    }

    // Prüfen beim Installieren (dss-core --format-pruefen, Plan 5.3)
    void formatCheck()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QString::fromLatin1(kColorVoteFileName));
        const auto write = [&](const QByteArray &bytes) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
            file.write(bytes);
        };

        DataFormatStatus s = checkDataFormat(dir.path());
        QVERIFY2(s.error.isEmpty() && s.unreadable.isEmpty() && s.newer.isEmpty(), qPrintable(s.error));

        write(QJsonDocument(validRoot()).toJson());
        s = checkDataFormat(dir.path());
        QVERIFY(s.unreadable.isEmpty() && s.newer.isEmpty() && s.older.isEmpty());

        QJsonObject root = validRoot();
        root.insert("hue", 400);
        write(QJsonDocument(root).toJson());
        s = checkDataFormat(dir.path());
        QCOMPARE(s.unreadable.size(), 1);
        QVERIFY2(s.unreadable.first().startsWith(QStringLiteral("farbwahl.json: ")), qPrintable(s.unreadable.first()));

        root.insert("format_version", 2);
        write(QJsonDocument(root).toJson());
        s = checkDataFormat(dir.path());
        QCOMPARE(s.newer, QStringList{QStringLiteral("farbwahl.json (Format 2)")});
    }
};

QTEST_GUILESS_MAIN(TestColorVote)
#include "tst_farbwahl.moc"
