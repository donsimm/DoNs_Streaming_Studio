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
// - Erstes Ziel ohne früheres: kein Übergang (from_hue = hue), weil der Farbton der Quelle je Quelle
//   verschieden sein kann; jedes weitere Ziel beginnt beim gerade gezeigten Farbton.

#include "coreservice.h"

#include "backgroundcolors.h"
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
    QJsonObject lastMessage;  // zuletzt verteilt, ohne elapsed_ms
};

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
    return {{QStringLiteral("hue"), hue ? QJsonValue(*hue) : QJsonValue(QJsonValue::Null)},
            {QStringLiteral("from_hue"), c.fromHue},
            {QStringLiteral("transition_ms"), double(dss::kHueTransitionMs)},
            {QStringLiteral("elapsed_ms"), double(elapsed)}};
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
    return dss::colorVoteMessage(info);
}

void CoreService::recalcColorVote(bool force)
{
    ColorCoreState &c = *m_color;
    const std::optional<double> before = c.vote.data().hue;
    // Gerade gezeigter Farbton (mitten im Übergang: dort beginnt der neue)
    const double shown = !before ? 0
                         : c.transition.isValid() ? dss::transitionHue(c.fromHue, *before, c.transition.elapsed())
                                                  : *before;
    const bool newTarget = c.vote.update(QDateTime::currentDateTimeUtc());
    if (newTarget) {
        c.fromHue = before ? shown : *c.vote.data().hue;
        c.transition.start();
        qInfo("Farbwahl: neues Ziel %.1f Grad", *c.vote.data().hue);
    }
    if (c.vote.changed() && c.fileError.isEmpty())
        c.saver->changed();
    QJsonObject message = colorVoteMessage();
    message.remove(QStringLiteral("elapsed_ms"));
    if (force || newTarget || message != c.lastMessage) {
        c.lastMessage = message;
        broadcast(colorVoteMessage());
    }
#if DSS_CORE_OVERLAY_SERVER
    if ((newTarget || force) && m_overlayServer)
        m_overlayServer->hueChanged();
#endif
}

void CoreService::applyColorVoteSettings()
{
    const dss::CoreSettings s = m_settings ? m_settings->settings() : dss::defaultCoreSettings();
    m_color->vote.setHalfLifeMinutes(s.colorVoteHalfLifeMinutes);
    syncColorRewards(); // neue Kosten auf Twitch (nur angemeldet und mit eigenen Belohnungen)
    recalcColorVote();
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
        m_color->vote.reset();
        qInfo("Farbwahl: Stand zurückgesetzt");
        recalcColorVote(true);
        send(socket, dss::changeResultMessage({requestId, true, QUuid(), QString(), QString()}));
        return;
    }
    createColorRewards(socket, requestId);
}

// --- Twitch ----------------------------------------------------------------------------------------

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
    // Kosten nur ändern, wo sie auf Twitch anders sind (eine Anfrage zum Lesen, dann je Farbe eine)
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
        for (dss::VoteColor color : own) {
            const QString id = c.vote.data().rewards.value(color).id;
            const auto found = std::find_if(result.rewards.cbegin(), result.rewards.cend(),
                                            [&](const dss::twitch::CustomReward &r) { return r.id == id; });
            if (found == result.rewards.cend() || found->cost == cost)
                continue;
            dss::twitch::updateCustomRewardCost(self->m_twitch->helix(), self->m_twitch->channel(), broadcaster, id,
                                                cost, [self, color, cost](const dss::twitch::HelixCallResult &r) {
                if (!self)
                    return;
                ColorCoreState &c = *self->m_color;
                if (r.ok) {
                    qInfo("Farbwahl: Kosten von %s auf Twitch jetzt %d", qPrintable(dss::voteColorKey(color)), cost);
                    c.rewardMessages.remove(color);
                } else {
                    qWarning("Farbwahl: Kosten von %s nicht geändert: %s", qPrintable(dss::voteColorKey(color)),
                             qPrintable(r.error));
                    c.rewardMessages.insert(color, QStringLiteral("Kosten nicht geändert: %1").arg(r.error));
                }
                self->recalcColorVote();
            });
        }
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
