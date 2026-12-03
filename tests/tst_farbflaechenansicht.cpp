// P17 F4: Ansichtslogik der Seite «Farbfläche» im Dock «Eigenschaften» ohne Qt Widgets
// (CLAUDE.md Regel 9, Checkliste docs/archiv/prompts/P17-quellen-checkliste.md): Zeile «Jetzt» mit
// denselben Wörtern wie «Hintergrund», Freigabe «Randbreite» nur beim Rahmen.

#include "colorareaview.h"

#include <QTest>

using namespace dss;

class TestColorAreaView : public QObject
{
    Q_OBJECT

private slots:
    void nowText()
    {
        ColorVoteInfo vote;
        QCOMPARE(colorAreaNowText(vote, false), QStringLiteral("–"));
        QCOMPARE(colorAreaNowText(std::nullopt, true), QStringLiteral("–"));
        QCOMPARE(colorAreaNowText(vote, true), QStringLiteral("noch keine Stimme"));
        vote.hue = 195;
        QCOMPARE(colorAreaNowText(vote, true), QStringLiteral("Türkis, 195 °"));
        vote.hue = 359.6; // gerundet 360 → 0
        QCOMPARE(colorAreaNowText(vote, true), QStringLiteral("Rot, 0 °"));
    }

    void pageView()
    {
        ColorAreaProperties area;
        ColorVoteInfo vote;
        vote.hue = 132;
        ColorAreaPageView v = colorAreaPageView(area, vote, true);
        QCOMPARE(v.nowText, QStringLiteral("Grün, 132 °"));
        QVERIFY(v.borderEnabled); // Standard: Rahmen
        area.shape = ColorAreaShape::Fill;
        v = colorAreaPageView(area, std::nullopt, false);
        QCOMPARE(v.nowText, QStringLiteral("–"));
        QVERIFY(!v.borderEnabled);
    }

    // V1: «Farbe», «Runde», «Jetzt» im Durchlauf, Hinweis zu fremden Belohnungen
    void reglerRows()
    {
        ColorAreaProperties area;
        ColorVoteInfo vote;
        ColorAreaPageView v = colorAreaPageView(area, vote, true);
        QCOMPARE(v.choice, ReglerChoice::Points);
        QCOMPARE(v.cycleMinutes, 5);
        QVERIFY(!v.cycleEnabled);
        QVERIFY(v.hint.isEmpty());

        vote.mode = ReglerMode::Auto;
        vote.anchorHue = 200;
        vote.anchorElapsedMs = 2000;
        vote.cycleMs = 60000;
        vote.rewards.insert(QStringLiteral("blue"), ColorRewardInfo{QString::fromLatin1(kRewardForeign), {}});
        SettingsInfo settings;
        settings.settings.colorMode = ReglerMode::Auto;
        settings.settings.colorCycleMinutes = 1;
        v = colorAreaPageView(area, vote, true, settings, 1000);
        QCOMPARE(v.nowText, QStringLiteral("Automatisch, 218 °"));
        QCOMPARE(v.choice, ReglerChoice::Auto);
        QCOMPARE(v.cycleMinutes, 1);
        QVERIFY(v.cycleEnabled);
        QCOMPARE(v.hint, QStringLiteral("Belohnungen nicht pausiert: von einem anderen Programm angelegt"));
        // Ohne Anker (sollte der Kern nicht schicken): Durchlauf ab 195° wie der Kern
        vote.anchorHue.reset();
        vote.anchorElapsedMs = 0;
        QCOMPARE(colorAreaNowText(vote, true), QStringLiteral("Automatisch, 195 °"));
        v = colorAreaPageView(area, vote, false, settings);
        QCOMPARE(v.nowText, QStringLiteral("–"));
        QVERIFY(v.hint.isEmpty());
    }

    // P17b-2: «Fest» für alle Quellen; «Farbton» des Kerns, P17b-3: grau nur bei Automatisch
    void reglerFixed()
    {
        ColorAreaProperties area;
        ColorVoteInfo vote;
        vote.mode = ReglerMode::Fixed;
        vote.fixedHue = 299;
        SettingsInfo settings;
        settings.settings.colorMode = ReglerMode::Fixed;
        settings.settings.colorFixedHue = 10.5;
        ColorAreaPageView v = colorAreaPageView(area, vote, true, settings);
        QCOMPARE(v.choice, ReglerChoice::Fixed);
        QVERIFY(v.hueEnabled && !v.cycleEnabled);
        QCOMPARE(v.hue, 10.5);
        QCOMPARE(v.hueToolTip, QStringLiteral("Fest: alle Quellen in diesem Farbton, Belohnungen auf Twitch pausiert"));
        QCOMPARE(v.nowText, QStringLiteral("Fest, Violett, 299 °"));
        v = colorAreaPageView(area, vote, true); // ohne settings aus color_vote
        QCOMPARE(v.choice, ReglerChoice::Fixed);
        QCOMPARE(v.hue, 299.0);
        // Kanalpunkte und Automatisch: Farbton grau mit Hinweis, Wert bleibt der des Kerns
        for (ReglerMode mode : {ReglerMode::Points, ReglerMode::Auto}) {
            settings.settings.colorMode = mode;
            v = colorAreaPageView(area, vote, true, settings);
            // P17b-3: frei auch bei Kanalpunkte (Farbe, solange niemand gewählt hat), grau bei Automatisch
            QCOMPARE(v.hueEnabled, mode == ReglerMode::Points);
            QCOMPARE(v.hue, 10.5);
            QCOMPARE(v.hueToolTip, mode == ReglerMode::Points
                                       ? QStringLiteral("Kanalpunkte: Farbe, solange niemand gewählt hat")
                                       : QStringLiteral("Im Modus Automatisch läuft der Farbton von selbst"));
        }
    }
};

QTEST_GUILESS_MAIN(TestColorAreaView)
#include "tst_farbflaechenansicht.moc"
