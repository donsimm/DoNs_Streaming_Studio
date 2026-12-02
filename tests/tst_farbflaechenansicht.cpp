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
};

QTEST_GUILESS_MAIN(TestColorAreaView)
#include "tst_farbflaechenansicht.moc"
