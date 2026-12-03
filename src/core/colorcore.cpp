// P16 Spur B im Kern (Plan P16, 8.2): Hintergrund und Farbwahl. In coreservice.cpp steht je nur ein
// Aufruf.
// B2: Bilder des Nutzers (Plan 5.1) aus userBackgroundDir(), geprüft beim Start und alle 10 s,
// background_files an alle Fenster, geliefert über den Overlay-Server (…/hintergrund/).
// B6: Farbwahl mit Kanalpunkten (Plan 5.3, 5.4): farbwahl.json, Einlösungen (twitch.reward_redeemed)
// zählen und auf Twitch erledigen, Nachholen beim Anmelden des Kanals, Belohnungen anlegen (nur per
// color_rewards_create), Kosten ändern, color_vote an die Fenster, «event: hue» an die Seiten.
// - Belohnungen «Farbe: …»: eine eigene (vom Studio, Client-ID der App) wird erledigt; eine fremde mit
//   gleichem Titel zählt nur (Twitch erlaubt das Erledigen nur der App, die sie angelegt hat).
// - Nachholen (Kanal angemeldet): offene Einlösungen (UNFULFILLED) der eigenen Belohnungen mit ihrem
//   Zeitpunkt zählen und erledigen; counted verhindert doppeltes Zählen.
// B9: Probelauf (Plan 5.5): Einlösungen mit der Marke demo zählen wie echte, auch mit den festen
// Kennungen aus demoRewardId, werden aber nie auf Twitch erledigt (kein PATCH).
// - Jedes Ziel beginnt beim gerade gezeigten Farbton, das erste beim festen Farbton (P17b-3: eine
//   Farbwahl für alle Quellen, kein Farbton je Quelle mehr).
// P17 B1: Durchlauf des Reglers (Plan P17 3.1 bis 3.3): [farbwahl] modus und runde_min, Anker bei
// jedem Wechsel ohne Sprung, Einlösungen zählen im Durchlauf weiter, wirken aber nicht; color_vote und
// «event: hue» mit mode, cycle_ms, anchor_hue, anchor_elapsed_ms und clock_ms. Der Durchlauf selbst
// schickt nichts, die Zeichner rechnen ihn (ReglerState, web/regler.js).
// P17 B2: Belohnungen pausieren (Plan P17 3.2): Im Durchlauf sind die eigenen Belohnungen (created) auf
// Twitch pausiert (is_paused), sonst freigegeben (P17b-1: auch im Modus «Fest»). Abgleich bei jedem Wechsel, beim Anmelden des Kanals
// und nach dem Anlegen, zusammen mit den Kosten (ein PATCH je Belohnung, nur wenn etwas abweicht).
// Fremde bleiben unberührt; mit --vorfuehrung nie pausieren oder freigeben. rewards_paused: alle
// eigenen sind laut Twitch pausiert (zuletzt gelesener oder geänderter Stand).

#include "coreservice.h"

#include "backgroundcolors.h"
#include "reglerstate.h"
#include "backgroundfiles.h"
#include "colorvote.h"
#include "configpaths.h"
#if DSS_CORE_OVERLAY_SERVER
#include "overlayserver.h"
#endif
#if DSS_CORE_TWITCH
#include "helixclient.h"
#include "helixrewards.h"
#include "twitchservice.h"
#endif

#include <QElapsedTimer>
#include <QLocalSocket>
#include <QPointer>
#include <QTimer>

#include <cmath>

namespace {

constexpr int kColorVoteSaveDelayMs = 1000; // Plan 5.3: verzögert 1 s
const char kRewardPrompt[] = "Färbt den Hintergrund. Der Regler wandert dorthin, wo am meisten Kanalpunkte liegen.";

QString rewardTitle(dss::VoteColor color)
{
    return QStringLiteral("Farbe: ") + dss::voteColorName(color);
}

QString hexColor(const dss::Rgb8 &c)
{
    return QStringLiteral("#%1%2%3").arg(c.r, 2, 16, QLatin1Char('0')).arg(c.g, 2, 16, QLatin1Char('0'))
        .arg(c.b, 2, 16, QLatin1Char('0')).toUpper();
}

} // namespace

struct ColorCoreState
{
    dss::ColorVote vote;
    QString path;
    QString fileError;
    dss::SaveScheduler *saver = nullptr;
    QTimer *recalc = nullptr;
    dss::events::Subscription redemptions;
    double fromHue = 0;
    QElapsedTimer transition; // ungültig: kein Übergang seit dem Start (gilt als beendet)
    QMap<dss::VoteColor, QString> rewardMessages; // Fehler beim Anlegen oder beim Ändern der Kosten
    QString syncedFor;        // Kanal, für den Abgleich und Nachholen gelaufen sind
    bool creating = false;
    QJsonObject lastMessage;  // zuletzt verteilt, ohne elapsed_ms, anchor_elapsed_ms und clock_ms
    // P17 B1: Durchlauf (Plan P17 3.1). Bei Auto läuft der Farbton ab anchorHue, seit anchor.
    dss::ReglerMode mode = dss::ReglerMode::Points;
    qint64 cycleMs = 0;
    double anchorHue = 0;
    QElapsedTimer anchor;
    QElapsedTimer clock;      // monotone Uhr des Kerns für clock_ms
    bool modeApplied = false; // Modus beim Start übernommen
    // P17b-1: Modus «Fest»: Übergang von fixedFrom nach fixedHue seit fixedTransition (ungültig: kein
    // Übergang seit dem Start, gilt als beendet)
    double fixedHue = dss::kColorAreaDefaultHue;
    double fixedFrom = dss::kColorAreaDefaultHue;
    QElapsedTimer fixedTransition;
    // P17 B2: Belohnungen pausieren
    bool demo = false;                          // --vorfuehrung: nie pausieren oder freigeben
    QMap<dss::VoteColor, bool> pausedOnTwitch;  // eigene Belohnungen, Stand laut Twitch
};

namespace {

qint64 fixedElapsedMs(const ColorCoreState &c)
{
    return c.fixedTransition.isValid() ? std::min(c.fixedTransition.elapsed(), dss::kHueTransitionMs)
                                       : dss::kHueTransitionMs;
}

// Gezeigter fester Farbton (mitten im Übergang dort, wo er gerade ist)
double shownFixedHue(const ColorCoreState &c)
{
    return dss::transitionHue(c.fixedFrom, c.fixedHue, fixedElapsedMs(c));
}

// Gerade gezeigter Farbton am Regler: im Durchlauf aus dem Anker, bei «Fest» und (P17b-3) bei
// «Kanalpunkte» ohne Stimme aus dem Übergang zum festen Farbton, sonst aus dem Übergang der
// Abstimmung (mitten im Übergang dort, wo er gerade ist). Gleich wie ReglerState::hue.
double shownHue(const ColorCoreState &c)
{
    if (c.mode == dss::ReglerMode::Auto)
        return dss::reglerHue(c.anchorHue, c.anchor.elapsed(), c.cycleMs);
    const std::optional<double> hue = c.vote.data().hue;
    if (c.mode == dss::ReglerMode::Fixed || !hue)
        return shownFixedHue(c);
    return c.transition.isValid() ? dss::transitionHue(c.fromHue, *hue, c.transition.elapsed()) : *hue;
}

// P17 B1: Modus und Runde übernehmen (Plan P17 3.1); true, wenn sich etwas geändert hat.
// - Start im Modus «Automatisch»: Durchlauf ab dem gespeicherten Ziel, sonst ab dem festen Farbton.
// - «Kanalpunkte» → «Automatisch» und neue Runde: neuer Anker beim gezeigten Farbton, ohne Sprung.
// - «Automatisch» → «Kanalpunkte»: Übergang vom gezeigten Farbton zum Ziel der Abstimmung mit Gewicht;
//   ohne Gewicht wird der gezeigte Farbton das Ziel (der Regler bleibt stehen).
// P17b-1: Modus «Fest» (fixedHue aus [farbwahl] farbton):
// - Start: gleich beim festen Farbton, ohne Übergang.
// - Wechsel nach «Fest» und neuer fester Farbton, wo er gilt: Übergang 4 s vom gezeigten Farbton zum
//   festen.
// - «Fest» → «Automatisch» und «Fest» → «Kanalpunkte» wie aus «Automatisch».
// P17b-3: Der feste Farbton gilt auch bei «Kanalpunkte», solange niemand gewählt hat (kein Ziel in
// farbwahl.json). Wechsel nach «Kanalpunkte» ohne Ziel und ohne Gewicht: Übergang zum festen Farbton.
bool applyRegler(ColorCoreState &c, dss::ReglerMode mode, qint64 cycleMs, double fixedHue)
{
    if (!c.modeApplied) {
        c.modeApplied = true;
        c.mode = mode;
        c.cycleMs = cycleMs;
        c.fixedHue = fixedHue;
        c.fixedFrom = fixedHue;
        if (mode == dss::ReglerMode::Auto) {
            c.anchorHue = c.vote.data().hue.value_or(fixedHue);
            c.anchor.start();
            qInfo("Farbwahl: Durchlauf ab %.1f Grad, Runde %lld s", c.anchorHue, static_cast<long long>(cycleMs / 1000));
        } else if (mode == dss::ReglerMode::Fixed) {
            qInfo("Farbwahl: fest auf %.1f Grad", fixedHue);
        }
        return false;
    }
    if (mode == c.mode && cycleMs == c.cycleMs && fixedHue == c.fixedHue)
        return false;
    const double shown = shownHue(c);
    const bool voted = c.vote.data().hue.has_value();
    const auto toFixed = [&c, fixedHue](double from) {
        c.fixedFrom = from;
        c.fixedTransition.start();
        qInfo("Farbwahl: fest, von %.1f nach %.1f Grad", from, fixedHue);
    };
    if (mode == dss::ReglerMode::Auto) {
        if (c.mode != mode || cycleMs != c.cycleMs) {
            c.anchorHue = shown;
            c.anchor.start();
            qInfo("Farbwahl: Durchlauf ab %.1f Grad, Runde %lld s", c.anchorHue, static_cast<long long>(cycleMs / 1000));
        }
        c.fixedFrom = fixedHue; // im Durchlauf ohne Wirkung, kein Übergang
        c.fixedTransition.invalidate();
    } else if (mode == dss::ReglerMode::Fixed) {
        toFixed(shown);
    } else if (c.mode != dss::ReglerMode::Points) {
        const std::optional<double> target = c.vote.targetHue(QDateTime::currentDateTimeUtc());
        if (target || voted) {
            c.vote.setHue(target.value_or(shown));
            c.fromHue = shown;
            c.transition.start();
            qInfo("Farbwahl: Kanalpunkte, von %.1f nach %.1f Grad", shown, *c.vote.data().hue);
        } else {
            toFixed(shown);
        }
    } else if (!voted) {
        toFixed(shownFixedHue(c)); // Kanalpunkte ohne Stimme: neue Startfarbe
    } else {
        c.fixedFrom = fixedHue; // Kanalpunkte mit Stimme: ohne Wirkung
        c.fixedTransition.invalidate();
    }
    c.mode = mode;
    c.cycleMs = cycleMs;
    c.fixedHue = fixedHue;
    return true;
}

} // namespace

void CoreService::setupBackgroundFiles()
{
    m_backgroundFiles = new dss::BackgroundFileWatcher(dss::userBackgroundDir(),
                                                       dss::kBackgroundCheckIntervalMs, this);
    connect(m_backgroundFiles, &dss::BackgroundFileWatcher::changed, this,
            [this] { broadcast(backgroundFilesMessage()); });
    setupColorVote(); // P16 B6
}

QJsonObject CoreService::backgroundFilesMessage() const
{
    return dss::backgroundFilesMessage(m_backgroundFiles->info());
}

void CoreService::connectBackgroundFiles()
{
#if DSS_CORE_OVERLAY_SERVER
    m_overlayServer->setBackgroundFiles(m_backgroundFiles);
    m_overlayServer->setHueSource([this] { return hueData(); }); // P16 B6
#endif
}

// --- P16 B6: Farbwahl ------------------------------------------------------------------------------

void CoreService::setupColorVote()
{
    m_color = std::make_shared<ColorCoreState>();
    ColorCoreState &c = *m_color;
    c.path = m_store->dataDir() + QLatin1Char('/') + QLatin1String(dss::kColorVoteFileName);
    QString error;
    switch (c.vote.load(c.path, &error)) {
    case dss::ColorVote::LoadResult::Missing:
        qInfo("Farbwahl: keine Datei, leerer Stand");
        break;
    case dss::ColorVote::LoadResult::Loaded:
        qInfo("Farbwahl: Stand geladen");
        break;
    case dss::ColorVote::LoadResult::Invalid:
        c.fileError = error;
        qCritical("Farbwahl: %s ungültig, nicht überschrieben, leerer Stand: %s", dss::kColorVoteFileName,
                  qPrintable(error));
        break;
    }
    if (const auto hue = c.vote.data().hue)
        c.fromHue = *hue;
    c.clock.start();
    c.saver = new dss::SaveScheduler(this, kColorVoteSaveDelayMs, kColorVoteSaveDelayMs);
    connect(c.saver, &dss::SaveScheduler::saveRequested, this, [this] {
        QString e;
        if (!saveColorVote(&e))
            qCritical("Farbwahl nicht gespeichert: %s", qPrintable(e));
    });
    c.recalc = new QTimer(this);
    c.recalc->setInterval(int(dss::kColorVoteRecalcMs));
    connect(c.recalc, &QTimer::timeout, this, [this] { recalcColorVote(); });
    c.recalc->start();
    c.redemptions = m_events->subscribe(this, {QStringLiteral("twitch.reward_redeemed")},
                                        [this](const dss::events::Event &event) { onColorRedeemed(event); });
    applyColorVoteSettings();
}

bool CoreService::saveColorVote(QString *error)
{
    ColorCoreState &c = *m_color;
    if (!c.vote.changed() || !c.fileError.isEmpty())
        return true; // ungültige Datei: nicht überschreiben (Plan 5.3)
    return c.vote.save(c.path, error);
}

QJsonObject CoreService::hueData() const
{
    const ColorCoreState &c = *m_color;
    const qint64 elapsed = c.transition.isValid() ? std::min(c.transition.elapsed(), dss::kHueTransitionMs)
                                                  : dss::kHueTransitionMs;
    const auto hue = c.vote.data().hue;
    // P17 B1: Felder des Durchlaufs wie in color_vote (anchor_* nur bei auto, sonst null)
    const bool autoMode = c.mode == dss::ReglerMode::Auto;
    return {{QStringLiteral("hue"), hue ? QJsonValue(*hue) : QJsonValue(QJsonValue::Null)},
            {QStringLiteral("from_hue"), c.fromHue},
            {QStringLiteral("transition_ms"), double(dss::kHueTransitionMs)},
            {QStringLiteral("elapsed_ms"), double(elapsed)},
            {QStringLiteral("mode"), dss::reglerModeKey(c.mode)},
            {QStringLiteral("cycle_ms"), double(c.cycleMs)},
            {QStringLiteral("anchor_hue"), autoMode ? QJsonValue(c.anchorHue) : QJsonValue(QJsonValue::Null)},
            {QStringLiteral("anchor_elapsed_ms"),
             autoMode ? QJsonValue(double(c.anchor.elapsed())) : QJsonValue(QJsonValue::Null)},
            {QStringLiteral("clock_ms"), double(c.clock.elapsed())},
            // P17b-1: Übergang zum festen Farbton; P17b-3: in jedem Modus
            {QStringLiteral("fixed_hue"), c.fixedHue},
            {QStringLiteral("fixed_from_hue"), c.fixedFrom},
            {QStringLiteral("fixed_elapsed_ms"), double(fixedElapsedMs(c))}};
}

QJsonObject CoreService::colorVoteMessage() const
{
    const ColorCoreState &c = *m_color;
    const QJsonObject hue = hueData();
    dss::ColorVoteInfo info;
    info.hue = c.vote.data().hue;
    info.fromHue = c.fromHue;
    info.transitionMs = dss::kHueTransitionMs;
    info.elapsedMs = qint64(hue.value(QStringLiteral("elapsed_ms")).toDouble());
    const QDateTime now = QDateTime::currentDateTimeUtc();
    for (dss::VoteColor color : dss::kVoteColors) {
        const QString key = dss::voteColorKey(color);
        info.points.insert(key, qint64(std::llround(c.vote.weight(color, now))));
        dss::ColorRewardInfo reward{QString::fromLatin1(dss::kRewardMissing), c.rewardMessages.value(color)};
        if (c.vote.data().rewards.contains(color))
            reward.state = QString::fromLatin1(c.vote.data().rewards.value(color).origin == dss::RewardOrigin::Studio
                                                   ? dss::kRewardCreated
                                                   : dss::kRewardForeign);
        else if (!reward.message.isEmpty())
            reward.state = QString::fromLatin1(dss::kRewardError);
        info.rewards.insert(key, reward);
    }
    info.halfLifeMinutes = c.vote.halfLifeMinutes();
    info.cost = m_settings ? m_settings->settings().colorVoteCost : dss::kColorVoteDefaultCost;
    info.fileError = c.fileError;
    // P17 B1, B2
    bool anyOwn = false;
    bool allPaused = true;
    for (auto it = c.vote.data().rewards.cbegin(); it != c.vote.data().rewards.cend(); ++it) {
        if (it->origin != dss::RewardOrigin::Studio)
            continue;
        anyOwn = true;
        allPaused = allPaused && c.pausedOnTwitch.value(it.key(), false);
    }
    info.rewardsPaused = anyOwn && allPaused;
    info.mode = c.mode;
    info.cycleMs = c.cycleMs;
    if (c.mode == dss::ReglerMode::Auto) {
        info.anchorHue = c.anchorHue;
        info.anchorElapsedMs = qint64(hue.value(QStringLiteral("anchor_elapsed_ms")).toDouble());
    }
    info.fixedHue = c.fixedHue; // P17b-1, P17b-3: in jedem Modus
    info.fixedFromHue = c.fixedFrom;
    info.fixedElapsedMs = qint64(hue.value(QStringLiteral("fixed_elapsed_ms")).toDouble());
    info.clockMs = qint64(hue.value(QStringLiteral("clock_ms")).toDouble());
    return dss::colorVoteMessage(info);
}

void CoreService::recalcColorVote(bool force)
{
    ColorCoreState &c = *m_color;
    const std::optional<double> before = c.vote.data().hue;
    // Gerade gezeigter Farbton der Abstimmung (mitten im Übergang: dort beginnt der neue); P17b-3:
    // das erste Ziel beginnt beim gezeigten festen Farbton
    const double shown = !before ? shownFixedHue(c)
                         : c.transition.isValid() ? dss::transitionHue(c.fromHue, *before, c.transition.elapsed())
                                                  : *before;
    const bool newTarget = c.vote.update(QDateTime::currentDateTimeUtc());
    if (newTarget) {
        c.fromHue = shown;
        c.transition.start();
        qInfo("Farbwahl: neues Ziel %.1f Grad", *c.vote.data().hue);
    }
    if (c.vote.changed() && c.fileError.isEmpty())
        c.saver->changed();
    QJsonObject message = colorVoteMessage();
    for (const char *ticking : {"elapsed_ms", "anchor_elapsed_ms", "clock_ms", "fixed_elapsed_ms"})
        message.remove(QLatin1String(ticking));
    if (force || newTarget || message != c.lastMessage) {
        c.lastMessage = message;
        broadcast(colorVoteMessage());
    }
#if DSS_CORE_OVERLAY_SERVER
    // P17 B1: Im Durchlauf wirkt ein neues Ziel nicht (Plan P17 3.2), die Seiten bekommen nichts
    const bool shownTarget = newTarget && c.mode == dss::ReglerMode::Points;
    if ((shownTarget || force) && m_overlayServer)
        m_overlayServer->hueChanged();
#endif
}

void CoreService::applyColorVoteSettings()
{
    const dss::CoreSettings s = m_settings ? m_settings->settings() : dss::defaultCoreSettings();
    m_color->vote.setHalfLifeMinutes(s.colorVoteHalfLifeMinutes);
    // P17 B1: Moduswechsel und neue Runde gehen sofort an Fenster und Seiten
    const bool regler = applyRegler(*m_color, s.colorMode, qint64(s.colorCycleMinutes) * 60000, s.colorFixedHue);
    syncColorRewards(); // neue Kosten auf Twitch (nur angemeldet und mit eigenen Belohnungen)
    recalcColorVote(regler);
}

void CoreService::onColorRedeemed(const dss::events::Event &event)
{
    ColorCoreState &c = *m_color;
    const QString rewardId = event.data.value(QStringLiteral("reward_id")).toString();
    // B9: Probelauf (Marke demo): auch die festen Kennungen aus demoRewardId zählen
    const bool demo = event.data.value(QLatin1String(dss::events::kDemoField)).toBool();
    std::optional<dss::VoteColor> color = c.vote.colorForReward(rewardId);
    if (!color && demo)
        color = dss::voteColorForDemoReward(rewardId);
    if (!color)
        return; // keine Belohnung der Farbwahl
    const QString redemptionId = event.data.value(QStringLiteral("redemption_id")).toString();
    const qint64 cost = qint64(event.data.value(QStringLiteral("reward_cost")).toDouble());
    const QDateTime at = event.time.isValid() ? event.time : QDateTime::currentDateTimeUtc();
    const dss::ColorVote::AddResult result = c.vote.addRedemption(redemptionId, *color, cost, at);
    if (result == dss::ColorVote::AddResult::Invalid) {
        qWarning("Farbwahl: Einlösung ungültig (Kennung leer, Kosten %lld oder Zeitpunkt), nicht gezählt",
                 static_cast<long long>(cost));
        return;
    }
    qInfo("Farbwahl: %s %s, %s, %lld Punkte", demo ? "Probelauf-Einlösung" : "Einlösung",
          result == dss::ColorVote::AddResult::Counted ? "gezählt" : "schon gezählt",
          qPrintable(dss::voteColorKey(*color)), static_cast<long long>(cost));
    if (result == dss::ColorVote::AddResult::Counted)
        recalcColorVote();
    // B9 (Plan 5.5): Probelauf geht nie nach Twitch, kein PATCH
    if (demo)
        return;
    // Entscheid Lotse 11: zählen, dann erledigen (auch bei Duplicate); fremde Belohnungen nicht.
    if (c.vote.data().rewards.value(*color).origin == dss::RewardOrigin::Studio
        && event.data.value(QStringLiteral("status")).toString() == QLatin1String("unfulfilled"))
        fulfillColorRedemption(rewardId, redemptionId);
}

void CoreService::handleColorVoteRequest(QLocalSocket *socket, const QJsonObject &message)
{
    const QString type = dss::messageType(message);
    qint64 requestId = 0;
    QString error;
    if (!dss::parseColorVoteRequest(message, &requestId, &error)) {
        sendError(socket, dss::err::kInvalidMessage, error, type);
        return;
    }
    if (type == QLatin1String(dss::msg::kColorVoteReset)) {
        if (!m_color->fileError.isEmpty()) {
            send(socket, dss::changeResultMessage({requestId, false, QUuid(), QString::fromLatin1(dss::err::kRejected),
                                                   QStringLiteral("farbwahl.json ist ungültig: %1").arg(m_color->fileError)}));
            return;
        }
        // P17b-3: bei «Kanalpunkte» danach Übergang vom gezeigten zum festen Farbton
        if (m_color->mode == dss::ReglerMode::Points) {
            m_color->fixedFrom = shownHue(*m_color);
            m_color->fixedTransition.start();
        }
        m_color->vote.reset();
        qInfo("Farbwahl: Stand zurückgesetzt");
        recalcColorVote(true);
        send(socket, dss::changeResultMessage({requestId, true, QUuid(), QString(), QString()}));
        return;
    }
    createColorRewards(socket, requestId);
}

// --- Twitch ----------------------------------------------------------------------------------------

void CoreService::setColorVoteDemo(bool demo)
{
    m_color->demo = demo;
}

void CoreService::connectColorVoteTwitch()
{
#if DSS_CORE_TWITCH
    connect(m_twitch, &dss::twitch::TwitchService::stateChanged, this, &CoreService::onColorTwitchChanged);
    onColorTwitchChanged();
#endif
}

void CoreService::onColorTwitchChanged()
{
#if DSS_CORE_TWITCH
    ColorCoreState &c = *m_color;
    dss::twitch::TwitchAuth *channel = m_twitch->channel();
    const bool ready = m_twitch->isActive() && channel->state() == dss::twitch::TwitchAuth::State::Ok
                       && !channel->userId().isEmpty();
    if (!ready) {
        c.syncedFor.clear();
        return;
    }
    if (c.syncedFor == channel->userId())
        return;
    c.syncedFor = channel->userId();
    syncColorRewards();
    catchUpRedemptions();
#endif
}

void CoreService::syncColorRewards()
{
#if DSS_CORE_TWITCH
    ColorCoreState &c = *m_color;
    if (!m_twitch || c.syncedFor.isEmpty() || !m_settings)
        return;
    const int cost = m_settings->settings().colorVoteCost;
    QList<dss::VoteColor> own;
    for (auto it = c.vote.data().rewards.cbegin(); it != c.vote.data().rewards.cend(); ++it) {
        if (it->origin == dss::RewardOrigin::Studio)
            own.append(it.key());
    }
    if (own.isEmpty())
        return;
    // Kosten und Pause (P17 B2) nur ändern, wo sie auf Twitch anders sind (eine Anfrage zum Lesen, dann
    // je Farbe höchstens eine). Der gewünschte Modus gilt beim Eintreffen der Antwort.
    const QPointer<CoreService> self(this);
    const QString broadcaster = c.syncedFor;
    dss::twitch::getCustomRewards(m_twitch->helix(), m_twitch->channel(), broadcaster,
                                  [self, own, cost, broadcaster](const dss::twitch::RewardsResult &result) {
        if (!self || !self->m_twitch)
            return;
        if (!result.ok) {
            qWarning("Farbwahl: Belohnungen nicht gelesen: %s", qPrintable(result.error));
            return;
        }
        ColorCoreState &c = *self->m_color;
        const bool pause = c.mode != dss::ReglerMode::Points; // P17b-1: auch bei «Fest»
        bool skippedDemo = false;
        for (dss::VoteColor color : own) {
            const QString id = c.vote.data().rewards.value(color).id;
            const auto found = std::find_if(result.rewards.cbegin(), result.rewards.cend(),
                                            [&](const dss::twitch::CustomReward &r) { return r.id == id; });
            if (found == result.rewards.cend())
                continue;
            c.pausedOnTwitch.insert(color, found->paused);
            dss::twitch::RewardChanges changes;
            if (found->cost != cost)
                changes.cost = cost;
            if (found->paused != pause) {
                if (c.demo)
                    skippedDemo = true; // Plan P17 3.2: mit --vorfuehrung nie ein PATCH für die Pause
                else
                    changes.paused = pause;
            }
            if (!changes.cost && !changes.paused)
                continue;
            dss::twitch::updateCustomReward(self->m_twitch->helix(), self->m_twitch->channel(), broadcaster, id,
                                            changes, [self, color, changes](const dss::twitch::HelixCallResult &r) {
                if (!self)
                    return;
                ColorCoreState &c = *self->m_color;
                const QString what = changes.cost && changes.paused ? QStringLiteral("Kosten und Pause")
                                     : changes.cost                ? QStringLiteral("Kosten")
                                                                   : QStringLiteral("Pause");
                if (r.ok) {
                    if (changes.cost)
                        qInfo("Farbwahl: Kosten von %s auf Twitch jetzt %d", qPrintable(dss::voteColorKey(color)),
                              *changes.cost);
                    if (changes.paused) {
                        c.pausedOnTwitch.insert(color, *changes.paused);
                        qInfo("Farbwahl: %s auf Twitch %s", qPrintable(dss::voteColorKey(color)),
                              *changes.paused ? "pausiert" : "freigegeben");
                    }
                    c.rewardMessages.remove(color);
                } else {
                    qWarning("Farbwahl: %s von %s nicht geändert: %s", qPrintable(what),
                             qPrintable(dss::voteColorKey(color)), qPrintable(r.error));
                    c.rewardMessages.insert(color, QStringLiteral("%1 nicht geändert: %2").arg(what, r.error));
                }
                self->recalcColorVote();
            });
        }
        if (skippedDemo)
            qInfo("Farbwahl: Belohnungen nicht %s (--vorfuehrung)", pause ? "pausiert" : "freigegeben");
        self->recalcColorVote(); // Stand der Pause laut Twitch
    });
#endif
}

void CoreService::catchUpRedemptions()
{
#if DSS_CORE_TWITCH
    ColorCoreState &c = *m_color;
    const QString broadcaster = c.syncedFor;
    const QPointer<CoreService> self(this);
    for (auto it = c.vote.data().rewards.cbegin(); it != c.vote.data().rewards.cend(); ++it) {
        if (it->origin != dss::RewardOrigin::Studio)
            continue; // fremde: Twitch gibt Einlösungen nur der App, die die Belohnung angelegt hat
        const dss::VoteColor color = it.key();
        const QString rewardId = it->id;
        dss::twitch::getUnfulfilledRedemptions(
            m_twitch->helix(), m_twitch->channel(), broadcaster, rewardId,
            [self, color, rewardId](const dss::twitch::RedemptionsResult &result) {
                if (!self)
                    return;
                if (!result.ok) {
                    qWarning("Farbwahl: offene Einlösungen von %s nicht gelesen: %s",
                             qPrintable(dss::voteColorKey(color)), qPrintable(result.error));
                    return;
                }
                ColorCoreState &c = *self->m_color;
                const int cost = self->m_settings ? self->m_settings->settings().colorVoteCost
                                                  : dss::kColorVoteDefaultCost;
                int counted = 0;
                for (const dss::twitch::Redemption &r : result.redemptions) {
                    const QDateTime at = r.redeemedAt.isValid() ? r.redeemedAt : QDateTime::currentDateTimeUtc();
                    const auto added = c.vote.addRedemption(r.id, color, r.cost > 0 ? r.cost : cost, at);
                    if (added == dss::ColorVote::AddResult::Invalid)
                        continue;
                    if (added == dss::ColorVote::AddResult::Counted)
                        ++counted;
                    self->fulfillColorRedemption(rewardId, r.id);
                }
                qInfo("Farbwahl: %d offene Einlösungen von %s nachgeholt, %d neu gezählt",
                      int(result.redemptions.size()), qPrintable(dss::voteColorKey(color)), counted);
                if (counted > 0)
                    self->recalcColorVote();
            });
    }
#endif
}

void CoreService::fulfillColorRedemption(const QString &rewardId, const QString &redemptionId)
{
#if DSS_CORE_TWITCH
    const QString broadcaster = m_color->syncedFor;
    if (!m_twitch || broadcaster.isEmpty()) {
        qWarning("Farbwahl: Einlösung nicht erledigt, Kanal nicht angemeldet (kommt beim Nachholen)");
        return;
    }
    dss::twitch::fulfillRedemption(m_twitch->helix(), m_twitch->channel(), broadcaster, rewardId, redemptionId,
                                   [](const dss::twitch::HelixCallResult &r) {
        if (!r.ok)
            qWarning("Farbwahl: Einlösung nicht erledigt: %s", qPrintable(r.error));
    });
#else
    Q_UNUSED(rewardId);
    Q_UNUSED(redemptionId);
#endif
}

void CoreService::createColorRewards(QLocalSocket *socket, qint64 requestId)
{
    const auto reject = [this, socket, requestId](const QString &text) {
        qWarning("Farbwahl: Belohnungen nicht angelegt: %s", qPrintable(text));
        send(socket, dss::changeResultMessage({requestId, false, QUuid(), QString::fromLatin1(dss::err::kRejected), text}));
    };
#if DSS_CORE_TWITCH
    ColorCoreState &c = *m_color;
    if (!m_twitch || c.syncedFor.isEmpty())
        return reject(QStringLiteral("Der Kanal ist nicht bei Twitch angemeldet."));
    if (!c.fileError.isEmpty())
        return reject(QStringLiteral("farbwahl.json ist ungültig: %1").arg(c.fileError));
    if (c.creating)
        return reject(QStringLiteral("Die Belohnungen werden schon angelegt."));
    c.creating = true;
    const QPointer<CoreService> self(this);
    const QPointer<QLocalSocket> target(socket);
    const QString broadcaster = c.syncedFor;
    // Zuerst alle Belohnungen des Kanals; gleicher Titel = schon da (eigene, wenn die Kennung bekannt
    // ist, sonst fremd: nicht anlegen). Fehlende anlegen, je Farbe eine Anfrage.
    dss::twitch::getCustomRewards(m_twitch->helix(), m_twitch->channel(), broadcaster,
                                  [self, target, requestId, broadcaster](const dss::twitch::RewardsResult &result) {
        if (!self)
            return;
        ColorCoreState &c = *self->m_color;
        const auto finish = [self, target, requestId]() {
            ColorCoreState &c = *self->m_color;
            c.creating = false;
            self->syncColorRewards(); // P17 B2: im Durchlauf auch neue Belohnungen pausieren
            QStringList failed;
            for (auto it = c.rewardMessages.cbegin(); it != c.rewardMessages.cend(); ++it)
                failed << QStringLiteral("%1: %2").arg(dss::voteColorName(it.key()), it.value());
            self->recalcColorVote(true);
            QLocalSocket *connected = target && self->m_clients.contains(target.data()) ? target.data() : nullptr;
            if (connected)
                self->send(connected, dss::changeResultMessage(
                                          {requestId, failed.isEmpty(), QUuid(),
                                           failed.isEmpty() ? QString() : QString::fromLatin1(dss::err::kRejected),
                                           failed.join(QStringLiteral("; "))}));
        };
        if (!result.ok) {
            c.creating = false;
            QLocalSocket *connected = target && self->m_clients.contains(target.data()) ? target.data() : nullptr;
            qWarning("Farbwahl: Belohnungen nicht gelesen: %s", qPrintable(result.error));
            if (connected)
                self->send(connected, dss::changeResultMessage({requestId, false, QUuid(),
                                                                QString::fromLatin1(dss::err::kRejected), result.error}));
            return;
        }
        const int cost = self->m_settings ? self->m_settings->settings().colorVoteCost : dss::kColorVoteDefaultCost;
        auto pending = std::make_shared<int>(0);
        QList<dss::VoteColor> toCreate;
        for (dss::VoteColor color : dss::kVoteColors) {
            const dss::ColorReward known = c.vote.data().rewards.value(color);
            const auto byId = std::find_if(result.rewards.cbegin(), result.rewards.cend(),
                                           [&](const dss::twitch::CustomReward &r) { return !known.id.isEmpty() && r.id == known.id; });
            if (byId != result.rewards.cend())
                continue; // schon da
            const auto byTitle = std::find_if(result.rewards.cbegin(), result.rewards.cend(),
                                              [&](const dss::twitch::CustomReward &r) { return r.title == rewardTitle(color); });
            if (byTitle != result.rewards.cend()) {
                c.vote.setReward(color, {byTitle->id, dss::RewardOrigin::Foreign});
                c.rewardMessages.remove(color);
                qInfo("Farbwahl: «%s» gibt es schon (fremd): zählen, nicht erledigen", qPrintable(rewardTitle(color)));
                continue;
            }
            toCreate.append(color);
        }
        if (toCreate.isEmpty()) {
            finish();
            return;
        }
        *pending = int(toCreate.size());
        for (dss::VoteColor color : std::as_const(toCreate)) {
            const dss::twitch::NewReward reward{rewardTitle(color), cost, QString::fromUtf8(kRewardPrompt),
                                                hexColor(dss::toRgb8(dss::barColor(dss::voteColorHue(color))))};
            dss::twitch::createCustomReward(self->m_twitch->helix(), self->m_twitch->channel(), broadcaster, reward,
                                            [self, color, pending, finish](const dss::twitch::CreateRewardResult &r) {
                if (!self)
                    return;
                ColorCoreState &c = *self->m_color;
                if (r.ok) {
                    c.vote.setReward(color, {r.reward.id, dss::RewardOrigin::Studio});
                    c.rewardMessages.remove(color);
                    qInfo("Farbwahl: «%s» angelegt", qPrintable(rewardTitle(color)));
                } else {
                    c.rewardMessages.insert(color, r.error);
                    qWarning("Farbwahl: «%s» nicht angelegt: %s", qPrintable(rewardTitle(color)), qPrintable(r.error));
                }
                if (--*pending == 0)
                    finish();
            });
        }
    });
#else
    reject(QStringLiteral("Der Kern ist ohne Twitch gebaut."));
#endif
}
