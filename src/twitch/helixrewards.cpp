#include "helixrewards.h"

#include "helixclient.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QUrlQuery>

#include <memory>

namespace dss::twitch {

namespace {

const QString kRewardsPath = QStringLiteral("/helix/channel_points/custom_rewards");
const QString kRedemptionsPath = QStringLiteral("/helix/channel_points/custom_rewards/redemptions");

CustomReward rewardFrom(const QJsonObject &o)
{
    return {o.value(QStringLiteral("id")).toString(), o.value(QStringLiteral("title")).toString(),
            o.value(QStringLiteral("cost")).toInt(), o.value(QStringLiteral("is_paused")).toBool()};
}

QUrlQuery broadcasterQuery(const QString &broadcasterId)
{
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("broadcaster_id"), broadcasterId);
    return query;
}

HelixCallResult callResult(const HelixClient::Reply &reply)
{
    return {reply.ok(), reply.status, reply.ok() ? QString() : reply.errorText()};
}

struct RedemptionPages
{
    HelixClient *helix;
    TokenSource *token;
    QString broadcasterId;
    QString rewardId;
    std::function<void(const RedemptionsResult &)> done;
    RedemptionsResult result;
    int pages = 0;
};

void fetchRedemptionPage(const std::shared_ptr<RedemptionPages> &state, const QString &after)
{
    QUrlQuery query = broadcasterQuery(state->broadcasterId);
    query.addQueryItem(QStringLiteral("reward_id"), state->rewardId);
    query.addQueryItem(QStringLiteral("status"), QStringLiteral("UNFULFILLED"));
    query.addQueryItem(QStringLiteral("sort"), QStringLiteral("OLDEST"));
    query.addQueryItem(QStringLiteral("first"), QStringLiteral("50"));
    if (!after.isEmpty())
        query.addQueryItem(QStringLiteral("after"), after);
    state->helix->get(state->token, kRedemptionsPath, query, [state](const HelixClient::Reply &reply) {
        if (!reply.ok()) {
            state->result.error = reply.errorText();
            state->done(state->result);
            return;
        }
        const QJsonArray data = reply.body.value(QStringLiteral("data")).toArray();
        for (const QJsonValue &v : data) {
            const QJsonObject o = v.toObject();
            Redemption r;
            r.id = o.value(QStringLiteral("id")).toString();
            r.rewardId = o.value(QStringLiteral("reward")).toObject().value(QStringLiteral("id")).toString();
            r.cost = o.value(QStringLiteral("reward")).toObject().value(QStringLiteral("cost")).toInt();
            r.redeemedAt = QDateTime::fromString(o.value(QStringLiteral("redeemed_at")).toString(), Qt::ISODateWithMs)
                               .toUTC();
            if (r.rewardId.isEmpty())
                r.rewardId = state->rewardId;
            if (!r.id.isEmpty())
                state->result.redemptions.append(r);
        }
        const QString cursor = reply.body.value(QStringLiteral("pagination")).toObject()
                                   .value(QStringLiteral("cursor")).toString();
        if (!cursor.isEmpty() && !data.isEmpty() && ++state->pages < kMaxRedemptionPages) {
            fetchRedemptionPage(state, cursor);
            return;
        }
        state->result.ok = true;
        state->done(state->result);
    });
}

} // namespace

void getCustomRewards(HelixClient *helix, TokenSource *token, const QString &broadcasterId,
                      std::function<void(const RewardsResult &)> done)
{
    helix->get(token, kRewardsPath, broadcasterQuery(broadcasterId), [done](const HelixClient::Reply &reply) {
        RewardsResult result;
        if (!reply.ok()) {
            result.error = reply.errorText();
            done(result);
            return;
        }
        result.ok = true;
        for (const QJsonValue &v : reply.body.value(QStringLiteral("data")).toArray())
            result.rewards.append(rewardFrom(v.toObject()));
        done(result);
    });
}

void createCustomReward(HelixClient *helix, TokenSource *token, const QString &broadcasterId,
                        const NewReward &reward, std::function<void(const CreateRewardResult &)> done)
{
    const QJsonObject body{{QStringLiteral("title"), reward.title},
                           {QStringLiteral("cost"), reward.cost},
                           {QStringLiteral("prompt"), reward.prompt},
                           {QStringLiteral("background_color"), reward.backgroundColor},
                           {QStringLiteral("is_user_input_required"), false},
                           {QStringLiteral("should_redemptions_skip_request_queue"), false}};
    helix->post(
        token, kRewardsPath, body,
        [done](const HelixClient::Reply &reply) {
            CreateRewardResult result;
            if (!reply.ok()) {
                result.error = reply.errorText();
                done(result);
                return;
            }
            result.reward = rewardFrom(reply.body.value(QStringLiteral("data")).toArray().first().toObject());
            result.ok = !result.reward.id.isEmpty();
            if (!result.ok)
                result.error = QStringLiteral("Twitch hat keine Kennung der Belohnung geschickt.");
            done(result);
        },
        broadcasterQuery(broadcasterId));
}

void updateCustomReward(HelixClient *helix, TokenSource *token, const QString &broadcasterId,
                        const QString &rewardId, const RewardChanges &changes,
                        std::function<void(const HelixCallResult &)> done)
{
    QUrlQuery query = broadcasterQuery(broadcasterId);
    query.addQueryItem(QStringLiteral("id"), rewardId);
    QJsonObject body;
    if (changes.cost)
        body.insert(QStringLiteral("cost"), *changes.cost);
    if (changes.paused)
        body.insert(QStringLiteral("is_paused"), *changes.paused);
    helix->patch(token, kRewardsPath, query, body,
                 [done](const HelixClient::Reply &reply) { done(callResult(reply)); });
}

void getUnfulfilledRedemptions(HelixClient *helix, TokenSource *token, const QString &broadcasterId,
                               const QString &rewardId, std::function<void(const RedemptionsResult &)> done)
{
    auto state = std::make_shared<RedemptionPages>(
        RedemptionPages{helix, token, broadcasterId, rewardId, std::move(done), {}, 0});
    fetchRedemptionPage(state, {});
}

void fulfillRedemption(HelixClient *helix, TokenSource *token, const QString &broadcasterId,
                       const QString &rewardId, const QString &redemptionId,
                       std::function<void(const HelixCallResult &)> done)
{
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("id"), redemptionId);
    query.addQueryItem(QStringLiteral("broadcaster_id"), broadcasterId);
    query.addQueryItem(QStringLiteral("reward_id"), rewardId);
    helix->patch(token, kRedemptionsPath, query, {{QStringLiteral("status"), QStringLiteral("FULFILLED")}},
                 [done](const HelixClient::Reply &reply) { done(callResult(reply)); });
}

} // namespace dss::twitch
