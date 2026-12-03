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
        QCOMPARE(v.hueToolTip, // P17b-2
                 QStringLiteral("Fest (nur dieser Hintergrund): nur diese Quelle, der Regler läuft für die anderen weiter"));
        QVERIFY(!v.barHeightEnabled);
    }

    // P17 V1: «Farbe» mit Automatisch, «Runde», «Jetzt» im Durchlauf, Hinweis zu fremden Belohnungen
    void reglerRows()
    {
        BackgroundProperties b;
        ColorVoteInfo vote;
        vote.hue = 195;
        // Ohne settings: Modus aus color_vote, Runde Standard
        BackgroundPageView v = backgroundPageView(b, vote, allValid(), true, QStringLiteral("/d"));
        QCOMPARE(v.choice, ReglerChoice::Points);
        QCOMPARE(v.cycleMinutes, 5);
        QVERIFY(!v.cycleEnabled && v.hueEnabled);

        // Durchlauf: Anker 200°, 1 min je Runde, Anker 2 s alt, 1 s nach dem Empfang → 218°
        vote.mode = ReglerMode::Auto;
        vote.anchorHue = 200;
        vote.anchorElapsedMs = 2000;
        vote.cycleMs = 60000;
        QCOMPARE(backgroundNowText(b, vote, true), QStringLiteral("Automatisch, 212 °"));
        QCOMPARE(backgroundNowText(b, vote, true, 1000), QStringLiteral("Automatisch, 218 °"));
        vote.anchorHue = 359;
        QCOMPARE(backgroundNowText(b, vote, true, 0), QStringLiteral("Automatisch, 11 °")); // über den Rand
        vote.anchorHue = 200;
        SettingsInfo settings;
        settings.settings.colorMode = ReglerMode::Auto;
        settings.settings.colorCycleMinutes = 3;
        v = backgroundPageView(b, vote, allValid(), true, QStringLiteral("/d"), settings, 1000);
        QCOMPARE(v.nowText, QStringLiteral("Automatisch, 218 °"));
        QCOMPARE(v.choice, ReglerChoice::Auto);
        QCOMPARE(v.cycleMinutes, 3);
        QVERIFY(v.cycleEnabled && !v.hueEnabled);
        QCOMPARE(v.hueToolTip, QStringLiteral("Im Modus Automatisch läuft der Farbton von selbst"));
        QVERIFY(v.hint.isEmpty());

        // settings gehen vor color_vote (Auswahl), «Jetzt» folgt color_vote
        settings.settings.colorMode = ReglerMode::Points;
        v = backgroundPageView(b, vote, allValid(), true, QStringLiteral("/d"), settings);
        QCOMPARE(v.choice, ReglerChoice::Points);
        QVERIFY(!v.cycleEnabled && v.hueEnabled);

        // Fremde Belohnung im Durchlauf: Hinweis über dem zu den Bildern
        vote.rewards.insert(QStringLiteral("red"), ColorRewardInfo{QString::fromLatin1(kRewardForeign), {}});
        const QString rewards = QStringLiteral("Belohnungen nicht pausiert: von einem anderen Programm angelegt");
        QCOMPARE(reglerRewardsHint(vote, true), rewards);
        QCOMPARE(reglerRewardsHint(vote, false), QString());
        BackgroundFilesInfo files = allValid();
        files.at(BackgroundFileKind::Image) = {};
        v = backgroundPageView(b, vote, files, true, QStringLiteral("/tmp/h"), settings);
        QCOMPARE(v.hint, rewards + QStringLiteral("\nBilder fehlen: bild.jpg in /tmp/h/"));
        vote.mode = ReglerMode::Points; // Kanalpunkte: Belohnungen sind nicht pausiert, kein Hinweis
        QCOMPARE(reglerRewardsHint(vote, true), QString());
        // P17b-1: Regler im Modus «Fest»: Belohnungen pausiert (Hinweis), «Jetzt» mit Farbname und Grad
        vote.mode = ReglerMode::Fixed;
        vote.fixedHue = 145.5;
        QCOMPARE(reglerRewardsHint(vote, true), rewards);
        QCOMPARE(backgroundNowText(b, vote, true, 5000), QStringLiteral("Fest, Grün, 146 °"));
        vote.fixedHue = 359.5;
        QCOMPARE(backgroundNowText(b, vote, true), QStringLiteral("Fest, Rot, 0 °"));
        vote.fixedHue.reset();
        vote.mode = ReglerMode::Auto;

        // Fest (nur dieser Hintergrund): Auswahl SourceFixed, Farbton der Quelle frei, kein Hinweis
        // zu Belohnungen, «Runde» grau; gilt unabhängig vom Modus des Kerns (P17b-2)
        b.hueMode = HueMode::Fixed;
        b.hue = 40;
        for (ReglerMode mode : {ReglerMode::Auto, ReglerMode::Points, ReglerMode::Fixed}) {
            settings.settings.colorMode = mode;
            v = backgroundPageView(b, vote, allValid(), true, QStringLiteral("/d"), settings);
            QCOMPARE(v.choice, ReglerChoice::SourceFixed);
            QCOMPARE(v.nowText, QStringLiteral("fest"));
            QVERIFY(!v.cycleEnabled && v.hueEnabled);
            QVERIFY(!v.hueFromCore);
            QCOMPARE(v.hue, 40.0);
            QVERIFY(v.hint.isEmpty());
        }
        QCOMPARE(reglerChoiceToolTip(true),
                 QStringLiteral("Kanalpunkte, Automatisch und Fest gelten für alle Hintergründe und Farbflächen\n"
                                "Fest: alle Quellen in diesem Farbton, Belohnungen auf Twitch pausiert\n"
                                "Fest (nur dieser Hintergrund): nur diese Quelle, der Regler läuft für die anderen weiter"));
        QCOMPARE(reglerChoiceToolTip(false),
                 QStringLiteral("Kanalpunkte, Automatisch und Fest gelten für alle Hintergründe und Farbflächen\n"
                                "Fest: alle Quellen in diesem Farbton, Belohnungen auf Twitch pausiert"));
        QCOMPARE(reglerCycleToolTip(), QStringLiteral("Runde gilt nur im Modus Automatisch"));
    }

    // P17b-2: Auswahl «Fest» (Modus des Kerns): «Farbton» zeigt den festen Farbton des Kerns
    void reglerFixed()
    {
        BackgroundProperties b;
        b.hue = 40;
        ColorVoteInfo vote;
        vote.mode = ReglerMode::Fixed;
        vote.fixedHue = 299;
        SettingsInfo settings;
        settings.settings.colorMode = ReglerMode::Fixed;
        settings.settings.colorFixedHue = 120.5;
        BackgroundPageView v = backgroundPageView(b, vote, allValid(), true, QStringLiteral("/d"), settings);
        QCOMPARE(v.choice, ReglerChoice::Fixed);
        QVERIFY(v.hueFromCore && v.hueEnabled && !v.cycleEnabled);
        QCOMPARE(v.hue, 120.5); // settings vor color_vote
        QCOMPARE(v.hueToolTip, QStringLiteral("Fest: alle Quellen in diesem Farbton, Belohnungen auf Twitch pausiert"));
        QCOMPARE(v.nowText, QStringLiteral("Fest, Violett, 299 °")); // «Jetzt» zeigt das Ziel aus color_vote
        // Ohne settings: Modus und Farbton aus color_vote, sonst der Standard
        v = backgroundPageView(b, vote, allValid(), true, QStringLiteral("/d"));
        QCOMPARE(v.choice, ReglerChoice::Fixed);
        QCOMPARE(v.hue, 299.0);
        vote.fixedHue.reset();
        QCOMPARE(shownReglerFixedHue(std::nullopt, vote), 195.0);
        QCOMPARE(shownReglerFixedHue(std::nullopt, std::nullopt), 195.0);
        // Kanalpunkte und Automatisch: Farbton der Quelle
        for (ReglerMode mode : {ReglerMode::Points, ReglerMode::Auto}) {
            settings.settings.colorMode = mode;
            v = backgroundPageView(b, vote, allValid(), true, QStringLiteral("/d"), settings);
            QVERIFY(!v.hueFromCore);
            QCOMPARE(v.hue, 40.0);
            QCOMPARE(v.hueEnabled, mode == ReglerMode::Points);
        }
    }

    // P16 B8: Bereich «Farbwahl mit Kanalpunkten» im Dialog «Einstellungen»
    void colorVoteSettings()
    {
        TwitchStatusInfo twitch;
        twitch.enabled = true;
        ColorVoteInfo vote;
        for (VoteColor c : kVoteColors)
            vote.rewards.insert(voteColorKey(c), {QString::fromLatin1(kRewardMissing), {}});

        // Ohne Verbindung bzw. ohne Twitch im Kern: grau
        ColorVoteSettingsView v = colorVoteSettingsView(vote, twitch, false);
        QVERIFY(!v.sectionEnabled && !v.createEnabled && !v.resetEnabled);
        QCOMPARE(v.rewardsText, QStringLiteral("–"));
        QCOMPARE(v.createToolTip, QStringLiteral("Keine Verbindung zum Kern"));
        TwitchStatusInfo noTwitch;
        v = colorVoteSettingsView(vote, noTwitch, true);
        QVERIFY(!v.sectionEnabled && !v.createEnabled && !v.resetEnabled);
        QCOMPARE(v.createToolTip, QStringLiteral("Der Kern ist ohne Twitch gebaut"));

        // Kanal nicht angemeldet: nicht angelegt, Knopf gesperrt mit Grund
        v = colorVoteSettingsView(vote, twitch, true);
        QVERIFY(v.sectionEnabled);
        QCOMPARE(v.rewardsText, QStringLiteral("nicht angelegt"));
        QCOMPARE(v.rewardsState, QString());
        QVERIFY(!v.createEnabled);
        QCOMPARE(v.createToolTip, QStringLiteral("Zuerst den Kanal im Bereich «Twitch» anmelden"));
        QCOMPARE(v.pointsText, QStringLiteral("noch keine Stimme"));
        QVERIFY(!v.resetEnabled);
        QCOMPARE(colorRewardsCreateQuestion(vote, 250),
                 QStringLiteral("Sechs Belohnungen «Farbe: Rot» bis «Farbe: Violett» zu je 250 Punkten auf deinem "
                                "Twitch-Kanal anlegen?"));

        // Angemeldet: frei; Grün fremd, Rest angelegt
        twitch.channel.login = QStringLiteral("testkanal");
        twitch.channel.state = QStringLiteral("ok");
        v = colorVoteSettingsView(vote, twitch, true);
        QVERIFY(v.createEnabled);
        for (VoteColor c : kVoteColors)
            vote.rewards[voteColorKey(c)].state = QString::fromLatin1(kRewardCreated);
        vote.rewards[QStringLiteral("green")].state = QString::fromLatin1(kRewardForeign);
        v = colorVoteSettingsView(vote, twitch, true);
        QCOMPARE(v.rewardsText, QStringLiteral("nicht vom Studio angelegt: Grün. Einlösungen zählen, werden aber "
                                               "nicht als erledigt markiert"));
        QCOMPARE(v.rewardsState, QStringLiteral("warning"));
        QVERIFY(!v.createEnabled);
        QCOMPARE(v.createToolTip, QStringLiteral("Alle sechs Belohnungen sind schon da"));
        vote.rewards[QStringLiteral("green")].state = QString::fromLatin1(kRewardCreated);
        v = colorVoteSettingsView(vote, twitch, true);
        QCOMPARE(v.rewardsText, QStringLiteral("6 angelegt"));
        QCOMPARE(v.rewardsState, QStringLiteral("normal"));

        // Fehler beim Anlegen und fehlende: rot, Knopf frei, Rückfrage nennt nur diese
        vote.rewards[QStringLiteral("blue")] = {QString::fromLatin1(kRewardError), QStringLiteral("HTTP 400")};
        vote.rewards[QStringLiteral("orange")].state = QString::fromLatin1(kRewardMissing);
        v = colorVoteSettingsView(vote, twitch, true);
        QCOMPARE(v.rewardsText, QStringLiteral("nicht angelegt: Blau: HTTP 400"));
        QCOMPARE(v.rewardsState, QStringLiteral("error"));
        QVERIFY(v.createEnabled);
        QCOMPARE(colorRewardsCreateQuestion(vote, 300),
                 QStringLiteral("Belohnungen «Farbe: Orange», «Farbe: Blau» zu je 300 Punkten auf deinem Twitch-Kanal anlegen?"));
        vote.rewards[QStringLiteral("blue")].state = QString::fromLatin1(kRewardCreated);
        v = colorVoteSettingsView(vote, twitch, true);
        QCOMPARE(v.rewardsText, QStringLiteral("5 angelegt, es fehlen: Orange"));
        QCOMPARE(v.rewardsState, QStringLiteral("warning"));

        // Stand: stärkste zuerst, Gleichstand in der Reihenfolge der Farben, ohne Nullen
        vote.points = {{QStringLiteral("red"), 120}, {QStringLiteral("turquoise"), 900},
                       {QStringLiteral("blue"), 120}, {QStringLiteral("violet"), 0}};
        QCOMPARE(colorVotePointsText(vote), QStringLiteral("Türkis 900 · Rot 120 · Blau 120"));
        v = colorVoteSettingsView(vote, twitch, true);
        QCOMPARE(v.pointsState, QStringLiteral("normal"));
        QVERIFY(v.resetEnabled);
        QCOMPARE(v.resetToolTip, QStringLiteral("Löscht alle Punkte (mit Rückfrage)"));

        // farbwahl.json ungültig: beide Knöpfe gesperrt, Meldung rot
        vote.fileError = QStringLiteral("Zeile 1: kein JSON");
        v = colorVoteSettingsView(vote, twitch, true);
        QVERIFY(!v.createEnabled && !v.resetEnabled);
        QCOMPARE(v.pointsText, QStringLiteral("farbwahl.json ist ungültig: Zeile 1: kein JSON"));
        QCOMPARE(v.pointsState, QStringLiteral("error"));
        QCOMPARE(colorVoteResetQuestion(), QStringLiteral("Abstimmung zurücksetzen? Alle Punkte verfallen, der "
                                                          "Hintergrund zeigt wieder seinen eigenen Farbton."));
    }
};

QTEST_GUILESS_MAIN(TestBackgroundView)
#include "tst_hintergrundansicht.moc"
