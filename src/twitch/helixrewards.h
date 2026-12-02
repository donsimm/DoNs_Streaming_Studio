#pragma once

#include "helixactions.h"

#include <QDateTime>
#include <QList>
#include <QString>

#include <functional>
#include <optional>

// Belohnungen mit Kanalpunkten über Helix (P16 B6, Plan P16 5.4). Je Aufruf genau eine Anfrage
// (Einlösungen: eine je Seite); was wann aufgerufen wird, entscheidet der Kern (colorcore.cpp).
// Recht: channel:manage:redemptions (Token des Kanals). Nie im Protokoll: Token, Namen der Zuschauer.
//
// - Belohnungen holen: GET /helix/channel_points/custom_rewards?broadcaster_id=… (alle des Kanals,
//   auch fremde, damit ein gleicher Titel gefunden wird).
// - Anlegen: POST …/custom_rewards?broadcaster_id=… mit title (höchstens 45 Zeichen, eindeutig im
//   Kanal), cost (ab 1), prompt, background_color (#RRGGBB), is_user_input_required false,
//   should_redemptions_skip_request_queue false (Einlösungen bleiben UNFULFILLED in der Warteschlange).
// - Ändern: PATCH …/custom_rewards?broadcaster_id=…&id=… nur mit den geänderten Feldern cost und
//   is_paused (P17 B2: pausiert nimmt Twitch keine Einlösungen an). Die Antwort von GET und PATCH
//   enthält is_paused.
// - Offene Einlösungen: GET …/custom_rewards/redemptions?broadcaster_id=…&reward_id=…&status=UNFULFILLED
//   &first=50, weitere Seiten mit after = pagination.cursor (höchstens kMaxRedemptionPages).
// - Erledigen: PATCH …/custom_rewards/redemptions?id=…&broadcaster_id=…&reward_id=… mit
//   {"status": "FULFILLED"}. Nur für Belohnungen, die dieselbe Client-ID angelegt hat (sonst 403).
//
// Quellen (ohne Netz, aus build/vorlage-p16/recherche-apis.md, Abschnitt 1; nicht online nachgeprüft):
//   https://dev.twitch.tv/docs/api/reference/#create-custom-rewards
//   https://dev.twitch.tv/docs/api/reference/#get-custom-reward
//   https://dev.twitch.tv/docs/api/reference/#update-custom-reward
//   https://dev.twitch.tv/docs/api/reference/#get-custom-reward-redemption
//   https://dev.twitch.tv/docs/api/reference/#update-redemption-status
//   Feldnamen der Antwort der Einlösungen (id, redeemed_at, reward.cost) sind [unsicher], nicht
//   wörtlich belegt.

namespace dss::twitch {

inline constexpr int kMaxRedemptionPages = 10; // 10 × 50 Einlösungen je Belohnung beim Nachholen

struct CustomReward
{
    QString id;
    QString title;
    int cost = 0;
    bool paused = false; // is_paused (P17 B2)
};

// P17 B2: Felder für PATCH, nur gesetzte gehen mit
struct RewardChanges
{
    std::optional<int> cost;
    std::optional<bool> paused;
};

struct RewardsResult
{
    bool ok = false;
    QList<CustomReward> rewards;
    QString error;
};

struct NewReward
{
    QString title;
    int cost = 0;
    QString prompt;
    QString backgroundColor; // #RRGGBB
};

struct CreateRewardResult
{
    bool ok = false;
    CustomReward reward;
    QString error;
};

struct Redemption
{
    QString id;
    QString rewardId;
    int cost = 0;
    QDateTime redeemedAt; // UTC
};

struct RedemptionsResult
{
    bool ok = false;
    QList<Redemption> redemptions; // älteste zuerst
    QString error;
};

// token muss leben, bis done aufgerufen ist (HelixClient).
void getCustomRewards(HelixClient *helix, TokenSource *token, const QString &broadcasterId,
                      std::function<void(const RewardsResult &)> done);
void createCustomReward(HelixClient *helix, TokenSource *token, const QString &broadcasterId,
                        const NewReward &reward, std::function<void(const CreateRewardResult &)> done);
void updateCustomReward(HelixClient *helix, TokenSource *token, const QString &broadcasterId,
                        const QString &rewardId, const RewardChanges &changes,
                        std::function<void(const HelixCallResult &)> done);
void getUnfulfilledRedemptions(HelixClient *helix, TokenSource *token, const QString &broadcasterId,
                               const QString &rewardId, std::function<void(const RedemptionsResult &)> done);
void fulfillRedemption(HelixClient *helix, TokenSource *token, const QString &broadcasterId,
                       const QString &rewardId, const QString &redemptionId,
                       std::function<void(const HelixCallResult &)> done);

} // namespace dss::twitch
