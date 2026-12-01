// P16 B7: Ansichtslogik der Seite «Hintergrund» im Dock «Eigenschaften» ohne Qt Widgets
// (CLAUDE.md Regel 9, Checkliste docs/archiv/prompts/P16-quellen-checkliste.md): Zeile «Jetzt»,
// Hinweis zu den Bildern, Freigabe «Höhe der Leiste», Tooltip des Farbtons.

#include "backgroundview.h"

#include <QDir>
#include <QTest>

using namespace dss;

namespace {

BackgroundFilesInfo allValid()
{
    BackgroundFilesInfo info;
    for (BackgroundFileInfo &f : info.files) {
        f.present = true;
        f.sha256 = QString(64, QLatin1Char('a'));
        f.width = 64;
        f.height = 36;
    }
    return info;
}

} // namespace

class TestBackgroundView : public QObject
{
    Q_OBJECT

private slots:
    void nearestColor()
    {
        QCOMPARE(nearestVoteColorName(195), QStringLiteral("Türkis"));
        QCOMPARE(nearestVoteColorName(170), QStringLiteral("Grün")); // Gleichstand (je 25): die frühere in der Liste
        QCOMPARE(nearestVoteColorName(171), QStringLiteral("Türkis"));
        QCOMPARE(nearestVoteColorName(160), QStringLiteral("Grün"));
        QCOMPARE(nearestVoteColorName(350), QStringLiteral("Rot"));     // über 0/360: 35 zu Rot, 45 zu Violett
        QCOMPARE(nearestVoteColorName(0), QStringLiteral("Rot"));
        QCOMPARE(nearestVoteColorName(330), QStringLiteral("Violett")); // 25 zu Violett, 55 zu Rot
    }

    void nowText()
    {
        BackgroundProperties b;
        ColorVoteInfo vote;
        QCOMPARE(backgroundNowText(b, vote, false), QStringLiteral("–"));
        QCOMPARE(backgroundNowText(b, std::nullopt, true), QStringLiteral("–"));
        QCOMPARE(backgroundNowText(b, vote, true), QStringLiteral("noch keine Stimme"));
        vote.hue = 195.0;
        QCOMPARE(backgroundNowText(b, vote, true), QStringLiteral("Türkis, 195 °"));
        vote.hue = 359.6; // gerundet 360 → 0
        QCOMPARE(backgroundNowText(b, vote, true), QStringLiteral("Rot, 0 °"));
        vote.hue = 132.4;
        QCOMPARE(backgroundNowText(b, vote, true), QStringLiteral("Grün, 132 °"));
        b.hueMode = HueMode::Fixed;
        QCOMPARE(backgroundNowText(b, vote, true), QStringLiteral("fest"));
        QCOMPARE(backgroundNowText(b, std::nullopt, false), QStringLiteral("fest"));
    }

    void filesHint()
    {
        const QString dir = QDir::homePath() + QStringLiteral("/.config/dons-streaming-studio/hintergrund");
        QCOMPARE(backgroundFilesHint(std::nullopt, dir), QString());
        BackgroundFilesInfo info = allValid();
        QCOMPARE(backgroundFilesHint(info, dir), QString());
        info.at(BackgroundFileKind::Glow) = {};
        QCOMPARE(backgroundFilesHint(info, dir),
                 QStringLiteral("Bilder fehlen: maske-glow.png in ~/.config/dons-streaming-studio/hintergrund/"));
        info.at(BackgroundFileKind::Image) = {};
        info.at(BackgroundFileKind::Waves) = {.present = true, .sha256 = {}, .width = 0, .height = 0,
                                              .error = QStringLiteral("maske-wellen.png: PNG ohne Alpha")};
        QCOMPARE(backgroundFilesHint(info, dir),
                 QStringLiteral("Bilder fehlen: bild.jpg, maske-glow.png in "
                                "~/.config/dons-streaming-studio/hintergrund/\n"
                                "maske-wellen.png: PNG ohne Alpha"));
        // Ordner ausserhalb des Heimordners bleibt ganz
        info = allValid();
        info.at(BackgroundFileKind::Image) = {};
        QCOMPARE(backgroundFilesHint(info, QStringLiteral("/tmp/x/hintergrund")),
                 QStringLiteral("Bilder fehlen: bild.jpg in /tmp/x/hintergrund/"));
    }

    void pageView()
    {
        BackgroundProperties b;
        BackgroundFilesInfo files;
        BackgroundPageView v = backgroundPageView(b, ColorVoteInfo(), files, true, QStringLiteral("/d"));
        QCOMPARE(v.nowText, QStringLiteral("noch keine Stimme"));
        QVERIFY(v.hint.startsWith(QStringLiteral("Bilder fehlen: bild.jpg, maske-wellen.png, maske-glow.png")));
        QCOMPARE(v.hueToolTip, QStringLiteral("Farbton, solange niemand gewählt hat"));
        QVERIFY(v.barHeightEnabled);
        // Ohne Verbindung kein Hinweis (Stand unbekannt)
        v = backgroundPageView(b, std::nullopt, files, false, QStringLiteral("/d"));
        QCOMPARE(v.nowText, QStringLiteral("–"));
        QVERIFY(v.hint.isEmpty());
        b.hueMode = HueMode::Fixed;
        b.bar = false;
        v = backgroundPageView(b, std::nullopt, allValid(), true, QStringLiteral("/d"));
        QCOMPARE(v.nowText, QStringLiteral("fest"));
        QVERIFY(v.hint.isEmpty());
        QVERIFY(v.hueToolTip.isEmpty());
        QVERIFY(!v.barHeightEnabled);
    }
};

QTEST_GUILESS_MAIN(TestBackgroundView)
#include "tst_hintergrundansicht.moc"
