#include "backgroundview.h"

#include "colorvote.h"
#include "reglerstate.h"

#include <QDir>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <utility>

namespace dss {

QString nearestVoteColorName(double hue)
{
    VoteColor best = kVoteColors.front();
    double bestDistance = 360;
    for (VoteColor c : kVoteColors) {
        // Abstand auf dem Farbkreis, 0 bis 180
        const double d = std::abs(std::remainder(hue - voteColorHue(c), 360.0));
        if (d < bestDistance) {
            bestDistance = d;
            best = c;
        }
    }
    return voteColorName(best);
}

QString backgroundNowText(const BackgroundProperties &background,
                          const std::optional<ColorVoteInfo> &vote, bool connected,
                          qint64 voteAgeMs)
{
    if (background.hueMode == HueMode::Fixed)
        return QStringLiteral("fest");
    if (!connected || !vote)
        return QStringLiteral("–");
    if (vote->mode == ReglerMode::Auto) {
        // Gleiche Formel wie die Zeichner (reglerstate.h); ohne Anker wie der Kern bei 195°
        const double hue = reglerHue(vote->anchorHue.value_or(kColorAreaDefaultHue),
                                     vote->anchorElapsedMs + std::max<qint64>(voteAgeMs, 0), vote->cycleMs);
        return QStringLiteral("Automatisch, %1 °").arg(int(std::lround(hue)) % 360);
    }
    if (vote->mode == ReglerMode::Fixed) { // P17b-1: Ziel des festen Farbtons
        const double hue = vote->fixedHue.value_or(kColorAreaDefaultHue);
        return QStringLiteral("Fest, %1, %2 °").arg(nearestVoteColorName(hue)).arg(int(std::lround(hue)) % 360);
    }
    if (!vote->hue)
        return QStringLiteral("noch keine Stimme");
    const int degrees = int(std::lround(*vote->hue)) % 360;
    return QStringLiteral("%1, %2 °").arg(nearestVoteColorName(*vote->hue)).arg(degrees);
}

QString backgroundFilesHint(const std::optional<BackgroundFilesInfo> &files, const QString &dir)
{
    if (!files)
        return {};
    QString shownDir = QDir::cleanPath(dir);
    const QString home = QDir::cleanPath(QDir::homePath());
    if (shownDir == home || shownDir.startsWith(home + QLatin1Char('/')))
        shownDir = QLatin1Char('~') + shownDir.mid(home.size());
    QStringList missing;
    QStringList lines;
    for (BackgroundFileKind kind : kBackgroundFileKinds) {
        const BackgroundFileInfo &f = files->at(kind);
        if (!f.present)
            missing << backgroundFileName(kind);
        else if (!f.error.isEmpty())
            lines << f.error;
    }
    if (!missing.isEmpty())
        lines.prepend(QStringLiteral("Bilder fehlen: %1 in %2/")
                          .arg(missing.join(QStringLiteral(", ")), shownDir));
    return lines.join(QLatin1Char('\n'));
}

ReglerMode shownReglerMode(const std::optional<SettingsInfo> &settings,
                           const std::optional<ColorVoteInfo> &vote)
{
    if (settings)
        return settings->settings.colorMode;
    return vote ? vote->mode : ReglerMode::Points;
}

int shownReglerCycle(const std::optional<SettingsInfo> &settings)
{
    return settings ? settings->settings.colorCycleMinutes : kReglerCycleDefaultMinutes;
}

double shownReglerFixedHue(const std::optional<SettingsInfo> &settings,
                           const std::optional<ColorVoteInfo> &vote)
{
    if (settings)
        return settings->settings.colorFixedHue;
    return vote && vote->fixedHue ? *vote->fixedHue : kColorAreaDefaultHue;
}

QString reglerRewardsHint(const std::optional<ColorVoteInfo> &vote, bool connected)
{
    if (!connected || !vote || vote->mode == ReglerMode::Points) // P17b-1: auch bei «Fest»
        return {};
    const bool foreign = std::any_of(vote->rewards.cbegin(), vote->rewards.cend(), [](const ColorRewardInfo &r) {
        return r.state == QLatin1String(kRewardForeign);
    });
    return foreign ? QStringLiteral("Belohnungen nicht pausiert: von einem anderen Programm angelegt") : QString();
}

QString reglerChoiceToolTip(bool withSourceFixed)
{
    QString text = QStringLiteral("Kanalpunkte, Automatisch und Fest gelten für alle Hintergründe und Farbflächen\n")
        + reglerFixedHueToolTip();
    if (withSourceFixed)
        text += QLatin1Char('\n') + reglerSourceFixedHueToolTip();
    return text;
}

QString reglerFixedHueToolTip()
{
    return QStringLiteral("Fest: alle Quellen in diesem Farbton, Belohnungen auf Twitch pausiert");
}

QString reglerSourceFixedHueToolTip()
{
    return QStringLiteral("Fest (nur dieser Hintergrund): nur diese Quelle, der Regler läuft für die anderen weiter");
}

QString reglerCycleToolTip()
{
    return QStringLiteral("Runde gilt nur im Modus Automatisch");
}

BackgroundPageView backgroundPageView(const BackgroundProperties &background,
                                      const std::optional<ColorVoteInfo> &vote,
                                      const std::optional<BackgroundFilesInfo> &files,
                                      bool connected, const QString &dir,
                                      const std::optional<SettingsInfo> &settings, qint64 voteAgeMs)
{
    BackgroundPageView v;
    v.nowText = backgroundNowText(background, vote, connected, voteAgeMs);
    // Hinweis zu den Belohnungen zuerst (eine Zeile, sonst schneidet die feste Höhe von drei Zeilen
    // ihn nach vielen Bilder-Zeilen ab), darunter die Bilder
    QStringList hints;
    if (connected) {
        if (background.hueMode == HueMode::Vote)
            hints << reglerRewardsHint(vote, connected);
        hints << backgroundFilesHint(files, dir);
    }
    hints.removeAll(QString());
    v.hint = hints.join(QLatin1Char('\n'));
    if (background.hueMode == HueMode::Fixed) {
        v.choice = ReglerChoice::SourceFixed;
    } else {
        switch (shownReglerMode(settings, vote)) {
        case ReglerMode::Auto: v.choice = ReglerChoice::Auto; break;
        case ReglerMode::Fixed: v.choice = ReglerChoice::Fixed; break;
        case ReglerMode::Points: v.choice = ReglerChoice::Points; break;
        }
    }
    v.cycleMinutes = shownReglerCycle(settings);
    v.cycleEnabled = v.choice == ReglerChoice::Auto;
    v.hueEnabled = v.choice != ReglerChoice::Auto;
    v.hueFromCore = v.choice == ReglerChoice::Fixed;
    v.hue = v.hueFromCore ? shownReglerFixedHue(settings, vote) : background.hue;
    switch (v.choice) {
    case ReglerChoice::Auto: v.hueToolTip = QStringLiteral("Im Modus Automatisch läuft der Farbton von selbst"); break;
    case ReglerChoice::Points: v.hueToolTip = QStringLiteral("Farbton, solange niemand gewählt hat"); break;
    case ReglerChoice::Fixed: v.hueToolTip = reglerFixedHueToolTip(); break;
    case ReglerChoice::SourceFixed: v.hueToolTip = reglerSourceFixedHueToolTip(); break;
    }
    v.barHeightEnabled = background.bar;
    return v;
}

namespace {

// Namen der Farben, deren Belohnung im Zustand state ist (fehlt im Stand = missing)
QStringList rewardColorNames(const ColorVoteInfo &vote, const char *state)
{
    QStringList names;
    for (VoteColor c : kVoteColors) {
        const QString s = vote.rewards.value(voteColorKey(c), ColorRewardInfo{QString::fromLatin1(kRewardMissing), {}}).state;
        if (s == QLatin1String(state))
            names << voteColorName(c);
    }
    return names;
}

} // namespace

QString colorVotePointsText(const ColorVoteInfo &vote)
{
    QList<std::pair<VoteColor, qint64>> list;
    for (VoteColor c : kVoteColors) {
        if (const qint64 p = vote.points.value(voteColorKey(c)); p > 0)
            list.append({c, p});
    }
    if (list.isEmpty())
        return QStringLiteral("noch keine Stimme");
    std::stable_sort(list.begin(), list.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
    QStringList parts;
    for (const auto &[color, points] : list)
        parts << QStringLiteral("%1 %2").arg(voteColorName(color)).arg(points);
    return parts.join(QStringLiteral(" · "));
}

ColorVoteSettingsView colorVoteSettingsView(const std::optional<ColorVoteInfo> &vote,
                                            const std::optional<TwitchStatusInfo> &twitch, bool connected)
{
    ColorVoteSettingsView v;
    v.sectionEnabled = connected && twitch && twitch->enabled;
    if (!connected || !vote) {
        v.rewardsText = v.pointsText = QStringLiteral("–");
        v.createToolTip = v.resetToolTip = QStringLiteral("Keine Verbindung zum Kern");
        return v;
    }
    if (!v.sectionEnabled) {
        v.rewardsText = v.pointsText = QStringLiteral("–");
        v.createToolTip = v.resetToolTip = QStringLiteral("Der Kern ist ohne Twitch gebaut");
        return v;
    }

    const QStringList created = rewardColorNames(*vote, kRewardCreated);
    const QStringList foreign = rewardColorNames(*vote, kRewardForeign);
    const QStringList missing = rewardColorNames(*vote, kRewardMissing);
    QStringList errors;
    for (VoteColor c : kVoteColors) {
        const ColorRewardInfo r = vote->rewards.value(voteColorKey(c));
        if (r.state == QLatin1String(kRewardError))
            errors << QStringLiteral("%1: %2").arg(voteColorName(c), r.message);
    }
    if (!errors.isEmpty()) {
        v.rewardsText = QStringLiteral("nicht angelegt: %1").arg(errors.join(QStringLiteral("; ")));
        v.rewardsState = QStringLiteral("error");
    } else if (!foreign.isEmpty()) {
        v.rewardsText = QStringLiteral("nicht vom Studio angelegt: %1. Einlösungen zählen, werden aber nicht "
                                       "als erledigt markiert")
                            .arg(foreign.join(QStringLiteral(", ")));
        v.rewardsState = QStringLiteral("warning");
    } else if (created.isEmpty()) {
        v.rewardsText = QStringLiteral("nicht angelegt");
    } else if (missing.isEmpty()) {
        v.rewardsText = QStringLiteral("%1 angelegt").arg(created.size());
        v.rewardsState = QStringLiteral("normal");
    } else {
        v.rewardsText = QStringLiteral("%1 angelegt, es fehlen: %2").arg(created.size()).arg(missing.join(QStringLiteral(", ")));
        v.rewardsState = QStringLiteral("warning");
    }

    const bool channelValid = !twitch->channel.login.isEmpty() && twitch->channel.state == QLatin1String("ok");
    const bool anyToCreate = !missing.isEmpty() || !errors.isEmpty();
    if (!vote->fileError.isEmpty())
        v.createToolTip = QStringLiteral("farbwahl.json ist ungültig");
    else if (!channelValid)
        v.createToolTip = QStringLiteral("Zuerst den Kanal im Bereich «Twitch» anmelden");
    else if (!anyToCreate)
        v.createToolTip = QStringLiteral("Alle sechs Belohnungen sind schon da");
    else
        v.createToolTip = QStringLiteral("Legt die fehlenden Belohnungen auf deinem Twitch-Kanal an (mit Rückfrage)");
    v.createEnabled = vote->fileError.isEmpty() && channelValid && anyToCreate;

    if (!vote->fileError.isEmpty()) {
        v.pointsText = QStringLiteral("farbwahl.json ist ungültig: %1").arg(vote->fileError);
        v.pointsState = QStringLiteral("error");
    } else {
        v.pointsText = colorVotePointsText(*vote);
        v.pointsState = v.pointsText == QLatin1String("noch keine Stimme") ? QString() : QStringLiteral("normal");
    }
    const bool anyPoints = std::any_of(vote->points.cbegin(), vote->points.cend(), [](qint64 p) { return p > 0; });
    v.resetEnabled = vote->fileError.isEmpty() && (anyPoints || vote->hue.has_value());
    if (!vote->fileError.isEmpty())
        v.resetToolTip = QStringLiteral("farbwahl.json ist ungültig");
    else if (!v.resetEnabled)
        v.resetToolTip = QStringLiteral("Noch keine Stimme");
    else
        v.resetToolTip = QStringLiteral("Löscht alle Punkte (mit Rückfrage)");
    return v;
}

QString colorRewardsCreateQuestion(const ColorVoteInfo &vote, int cost)
{
    QStringList toCreate = rewardColorNames(vote, kRewardMissing) + rewardColorNames(vote, kRewardError);
    if (toCreate.size() == kVoteColorCount)
        return QStringLiteral("Sechs Belohnungen «Farbe: Rot» bis «Farbe: Violett» zu je %1 Punkten auf deinem "
                              "Twitch-Kanal anlegen?").arg(cost);
    // In der Reihenfolge der Farben
    QStringList ordered;
    for (VoteColor c : kVoteColors) {
        if (toCreate.contains(voteColorName(c)))
            ordered << QStringLiteral("«Farbe: %1»").arg(voteColorName(c));
    }
    return QStringLiteral("Belohnungen %1 zu je %2 Punkten auf deinem Twitch-Kanal anlegen?")
        .arg(ordered.join(QStringLiteral(", ")))
        .arg(cost);
}

QString colorVoteResetQuestion()
{
    // Nicht «die Farbe bleibt stehen» (Checkliste): ColorVote::reset löscht auch das Ziel, danach gilt
    // der Farbton der Quelle.
    return QStringLiteral("Abstimmung zurücksetzen? Alle Punkte verfallen, der Hintergrund zeigt wieder "
                          "seinen eigenen Farbton.");
}

} // namespace dss
