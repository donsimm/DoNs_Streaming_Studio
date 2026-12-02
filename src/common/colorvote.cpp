// Quellen:
//   QDateTime ISO 8601 mit Millisekunden (Qt::ISODateWithMs): https://doc.qt.io/qt-6.8/qt.html#DateFormat-enum
//   Atomar speichern: https://doc.qt.io/qt-6.8/qsavefile.html

#include "colorvote.h"

#include "backgroundcolors.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>
#include <cmath>

namespace dss {

namespace {

int indexOf(VoteColor color)
{
    return int(color);
}

bool fail(QString *error, const QString &path, const QString &message)
{
    *error = QStringLiteral("Feld «%1»: %2").arg(path, message);
    return false;
}

bool onlyKeys(const QJsonObject &o, const QStringList &keys, const QString &path, QString *error)
{
    for (auto it = o.begin(); it != o.end(); ++it) {
        if (!keys.contains(it.key()))
            return fail(error, path + it.key(), QStringLiteral("unbekanntes Feld"));
    }
    for (const QString &key : keys) {
        if (!o.contains(key))
            return fail(error, path + key, QStringLiteral("fehlt"));
    }
    return true;
}

QStringList allColorKeys()
{
    QStringList keys;
    for (VoteColor color : kVoteColors)
        keys.append(voteColorKey(color));
    return keys;
}

bool readWeight(const QJsonValue &json, const QString &path, ColorWeight *out, QString *error)
{
    if (!json.isObject())
        return fail(error, path, QStringLiteral("muss ein Objekt sein"));
    const QJsonObject o = json.toObject();
    const QString prefix = path + QLatin1Char('.');
    if (!onlyKeys(o, {QStringLiteral("weight"), QStringLiteral("at")}, prefix, error))
        return false;
    const QJsonValue weight = o.value(QStringLiteral("weight"));
    if (!weight.isDouble() || !std::isfinite(weight.toDouble()) || weight.toDouble() < 0)
        return fail(error, prefix + QStringLiteral("weight"), QStringLiteral("muss eine Zahl ab 0 sein"));
    const QJsonValue at = o.value(QStringLiteral("at"));
    ColorWeight result;
    result.weight = weight.toDouble();
    if (at.isNull()) {
        if (result.weight != 0)
            return fail(error, prefix + QStringLiteral("at"), QStringLiteral("darf nur bei weight 0 null sein"));
    } else {
        const QDateTime time = QDateTime::fromString(at.toString(), Qt::ISODateWithMs);
        if (!at.isString() || !time.isValid())
            return fail(error, prefix + QStringLiteral("at"),
                        QStringLiteral("muss ein Zeitpunkt nach ISO 8601 (2026-12-01T12:00:00.000Z) oder null sein"));
        result.at = time.toUTC();
    }
    *out = result;
    return true;
}

} // namespace

QString voteColorKey(VoteColor color)
{
    switch (color) {
    case VoteColor::Red: return QStringLiteral("red");
    case VoteColor::Orange: return QStringLiteral("orange");
    case VoteColor::Green: return QStringLiteral("green");
    case VoteColor::Turquoise: return QStringLiteral("turquoise");
    case VoteColor::Blue: return QStringLiteral("blue");
    case VoteColor::Violet: return QStringLiteral("violet");
    }
    return {};
}

std::optional<VoteColor> voteColorFromKey(const QString &key)
{
    for (VoteColor color : kVoteColors) {
        if (voteColorKey(color) == key)
            return color;
    }
    return std::nullopt;
}

QString voteColorName(VoteColor color)
{
    switch (color) {
    case VoteColor::Red: return QStringLiteral("Rot");
    case VoteColor::Orange: return QStringLiteral("Orange");
    case VoteColor::Green: return QStringLiteral("Grün");
    case VoteColor::Turquoise: return QStringLiteral("Türkis");
    case VoteColor::Blue: return QStringLiteral("Blau");
    case VoteColor::Violet: return QStringLiteral("Violett");
    }
    return {};
}

QString demoRewardId(VoteColor color)
{
    return QStringLiteral("vorfuehrung-") + voteColorKey(color);
}

std::optional<VoteColor> voteColorForDemoReward(const QString &rewardId)
{
    for (VoteColor color : kVoteColors) {
        if (demoRewardId(color) == rewardId)
            return color;
    }
    return std::nullopt;
}

double voteColorHue(VoteColor color)
{
    // Plan 5.3, Farbtöne in OKLCH
    switch (color) {
    case VoteColor::Red: return 25;
    case VoteColor::Orange: return 60;
    case VoteColor::Green: return 145;
    case VoteColor::Turquoise: return 195;
    case VoteColor::Blue: return 255;
    case VoteColor::Violet: return 305;
    }
    return 0;
}

QString rewardOriginKey(RewardOrigin origin)
{
    return origin == RewardOrigin::Foreign ? QStringLiteral("foreign") : QStringLiteral("studio");
}

QByteArray serializeColorVote(const ColorVoteData &data)
{
    QJsonObject colors;
    for (VoteColor color : kVoteColors) {
        const ColorWeight &w = data.weights[indexOf(color)];
        colors.insert(voteColorKey(color),
                      QJsonObject{{QStringLiteral("weight"), w.weight},
                                  {QStringLiteral("at"), w.at.isValid()
                                                              ? QJsonValue(w.at.toUTC().toString(Qt::ISODateWithMs))
                                                              : QJsonValue(QJsonValue::Null)}});
    }
    QJsonObject rewards;
    for (auto it = data.rewards.cbegin(); it != data.rewards.cend(); ++it) {
        rewards.insert(voteColorKey(it.key()), QJsonObject{{QStringLiteral("id"), it->id},
                                                           {QStringLiteral("origin"), rewardOriginKey(it->origin)}});
    }
    const QJsonObject root{{QStringLiteral("format_version"), kColorVoteFormatVersion},
                           {QStringLiteral("colors"), colors},
                           {QStringLiteral("reward_ids"), rewards},
                           {QStringLiteral("counted"), QJsonArray::fromStringList(data.counted)},
                           {QStringLiteral("hue"), data.hue ? QJsonValue(*data.hue) : QJsonValue(QJsonValue::Null)}};
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

bool parseColorVote(const QByteArray &bytes, ColorVoteData *data, QString *error)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
    if (!doc.isObject()) {
        *error = doc.isNull() ? parseError.errorString() : QStringLiteral("muss ein JSON-Objekt sein");
        return false;
    }
    const QJsonObject root = doc.object();
    const QJsonValue version = root.value(QStringLiteral("format_version"));
    if (!version.isDouble() || std::trunc(version.toDouble()) != version.toDouble())
        return fail(error, QStringLiteral("format_version"), QStringLiteral("fehlt oder ist keine ganze Zahl"));
    if (version.toInt() != kColorVoteFormatVersion) {
        *error = QStringLiteral("format_version %1 ist unbekannt, erwartet %2.")
                     .arg(version.toDouble()).arg(kColorVoteFormatVersion);
        return false;
    }
    if (!onlyKeys(root, {QStringLiteral("format_version"), QStringLiteral("colors"), QStringLiteral("reward_ids"),
                         QStringLiteral("counted"), QStringLiteral("hue")},
                  QString(), error))
        return false;

    ColorVoteData result;
    const QJsonValue colors = root.value(QStringLiteral("colors"));
    if (!colors.isObject())
        return fail(error, QStringLiteral("colors"), QStringLiteral("muss ein Objekt sein"));
    if (!onlyKeys(colors.toObject(), allColorKeys(), QStringLiteral("colors."), error))
        return false;
    for (VoteColor color : kVoteColors) {
        const QString key = voteColorKey(color);
        if (!readWeight(colors.toObject().value(key), QStringLiteral("colors.") + key, &result.weights[indexOf(color)],
                        error))
            return false;
    }

    const QJsonValue rewards = root.value(QStringLiteral("reward_ids"));
    if (!rewards.isObject())
        return fail(error, QStringLiteral("reward_ids"), QStringLiteral("muss ein Objekt sein"));
    const QJsonObject rewardsObject = rewards.toObject();
    QSet<QString> rewardIds;
    for (auto it = rewardsObject.begin(); it != rewardsObject.end(); ++it) {
        const QString path = QStringLiteral("reward_ids.") + it.key();
        const std::optional<VoteColor> color = voteColorFromKey(it.key());
        if (!color)
            return fail(error, path, QStringLiteral("unbekannte Farbe"));
        if (!it.value().isObject())
            return fail(error, path, QStringLiteral("muss ein Objekt sein"));
        const QJsonObject o = it.value().toObject();
        if (!onlyKeys(o, {QStringLiteral("id"), QStringLiteral("origin")}, path + QLatin1Char('.'), error))
            return false;
        ColorReward reward;
        reward.id = o.value(QStringLiteral("id")).toString();
        if (!o.value(QStringLiteral("id")).isString() || reward.id.trimmed().isEmpty())
            return fail(error, path + QStringLiteral(".id"), QStringLiteral("muss ein nicht leerer Text sein"));
        if (rewardIds.contains(reward.id))
            return fail(error, path + QStringLiteral(".id"), QStringLiteral("gehört schon zu einer anderen Farbe"));
        rewardIds.insert(reward.id);
        const QString origin = o.value(QStringLiteral("origin")).toString();
        if (origin == QLatin1String("studio"))
            reward.origin = RewardOrigin::Studio;
        else if (origin == QLatin1String("foreign"))
            reward.origin = RewardOrigin::Foreign;
        else
            return fail(error, path + QStringLiteral(".origin"), QStringLiteral("muss studio oder foreign sein"));
        result.rewards.insert(*color, reward);
    }

    const QJsonValue counted = root.value(QStringLiteral("counted"));
    if (!counted.isArray())
        return fail(error, QStringLiteral("counted"), QStringLiteral("muss eine Liste sein"));
    if (counted.toArray().size() > kColorVoteCountedMax)
        return fail(error, QStringLiteral("counted"),
                    QStringLiteral("höchstens %1 Einträge").arg(kColorVoteCountedMax));
    QSet<QString> seen;
    for (const QJsonValue &entry : counted.toArray()) {
        if (!entry.isString() || entry.toString().isEmpty())
            return fail(error, QStringLiteral("counted"), QStringLiteral("Einträge müssen nicht leere Texte sein"));
        if (seen.contains(entry.toString()))
            return fail(error, QStringLiteral("counted"), QStringLiteral("«%1» doppelt").arg(entry.toString()));
        seen.insert(entry.toString());
        result.counted.append(entry.toString());
    }

    const QJsonValue hue = root.value(QStringLiteral("hue"));
    if (!hue.isNull()) {
        if (!hue.isDouble() || !(hue.toDouble() >= 0 && hue.toDouble() < 360))
            return fail(error, QStringLiteral("hue"), QStringLiteral("muss eine Zahl von 0 bis unter 360 oder null sein"));
        result.hue = hue.toDouble();
    }
    *data = result;
    return true;
}

void ColorVote::setHalfLifeMinutes(int minutes)
{
    m_halfLifeMinutes = std::clamp(minutes, kColorVoteMinHalfLifeMinutes, kColorVoteMaxHalfLifeMinutes);
}

void ColorVote::setData(const ColorVoteData &data)
{
    m_data = data;
    m_counted = QSet<QString>(data.counted.cbegin(), data.counted.cend());
}

void ColorVote::setHue(double hue)
{
    const double h = normalizeHue(hue);
    if (m_data.hue == h)
        return;
    m_data.hue = h;
    m_changed = true;
}

double ColorVote::decayed(const ColorWeight &weight, const QDateTime &now) const
{
    if (!weight.at.isValid() || weight.weight == 0)
        return 0;
    // Uhr zurückgestellt: nicht anwachsen lassen
    const qint64 ageMs = std::max<qint64>(0, weight.at.msecsTo(now));
    return weight.weight * std::exp2(-double(ageMs) / (double(m_halfLifeMinutes) * 60000.0));
}

ColorVote::AddResult ColorVote::addRedemption(const QString &redemptionId, VoteColor color, qint64 cost,
                                              const QDateTime &at)
{
    if (redemptionId.isEmpty() || cost < 1 || !at.isValid())
        return AddResult::Invalid;
    if (m_counted.contains(redemptionId))
        return AddResult::Duplicate;

    ColorWeight &w = m_data.weights[indexOf(color)];
    const QDateTime when = at.toUTC();
    if (!w.at.isValid() || when >= w.at) {
        w.weight = decayed(w, when) + double(cost);
        w.at = when;
    } else {
        // Nachgeholte ältere Einlösung: auf den Zeitpunkt des Gewichts verblasst dazuzählen
        w.weight += decayed(ColorWeight{double(cost), when}, w.at);
    }

    m_data.counted.append(redemptionId);
    m_counted.insert(redemptionId);
    while (m_data.counted.size() > kColorVoteCountedMax)
        m_counted.remove(m_data.counted.takeFirst());
    m_changed = true;
    return AddResult::Counted;
}

void ColorVote::reset()
{
    m_data.weights = {};
    m_data.hue.reset();
    m_changed = true;
}

void ColorVote::setReward(VoteColor color, const ColorReward &reward)
{
    if (m_data.rewards.value(color) == reward && m_data.rewards.contains(color))
        return;
    m_data.rewards.insert(color, reward);
    m_changed = true;
}

std::optional<VoteColor> ColorVote::colorForReward(const QString &rewardId) const
{
    if (rewardId.isEmpty())
        return std::nullopt;
    for (auto it = m_data.rewards.cbegin(); it != m_data.rewards.cend(); ++it) {
        if (it->id == rewardId)
            return it.key();
    }
    return std::nullopt;
}

double ColorVote::weight(VoteColor color, const QDateTime &now) const
{
    return decayed(m_data.weights[indexOf(color)], now);
}

std::optional<double> ColorVote::targetHue(const QDateTime &now) const
{
    std::array<double, kVoteColorCount> weights{};
    for (int i = 0; i < kVoteColorCount; ++i)
        weights[i] = decayed(m_data.weights[i], now);

    // Spitze; Gleichstand (bis auf Rundung): die Farbe, die zuletzt Punkte bekam, sonst die erste
    int peak = 0;
    for (int i = 1; i < kVoteColorCount; ++i) {
        const double tolerance = 1e-9 * std::max(weights[i], weights[peak]);
        if (weights[i] > weights[peak] + tolerance
            || (std::abs(weights[i] - weights[peak]) <= tolerance && m_data.weights[i].at > m_data.weights[peak].at))
            peak = i;
    }
    if (weights[peak] < kColorVoteMinWeight)
        return std::nullopt;

    // Gewichteter Mittelwert der Bögen von der Spitze aus (je höchstens 180 Grad, also eindeutig)
    const double peakHue = voteColorHue(kVoteColors[peak]);
    double sum = 0;
    double offset = 0;
    for (int step : {-1, 0, 1}) {
        const int i = (peak + step + kVoteColorCount) % kVoteColorCount;
        sum += weights[i];
        offset += weights[i] * hueDelta(peakHue, voteColorHue(kVoteColors[i]));
    }
    return normalizeHue(peakHue + offset / sum);
}

bool ColorVote::update(const QDateTime &now)
{
    const std::optional<double> target = targetHue(now);
    if (!target)
        return false;
    if (m_data.hue && std::abs(hueDelta(*m_data.hue, *target)) < kColorVoteMinHueChange)
        return false;
    m_data.hue = *target;
    m_changed = true;
    return true;
}

ColorVote::LoadResult ColorVote::load(const QString &path, QString *error)
{
    setData(ColorVoteData());
    m_changed = false;
    m_fileInvalid = false;
    QFile file(path);
    if (!file.exists())
        return LoadResult::Missing;
    if (!file.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("%1 kann nicht gelesen werden (%2)").arg(path, file.errorString());
        m_fileInvalid = true;
        return LoadResult::Invalid;
    }
    ColorVoteData data;
    QString parseError;
    if (!parseColorVote(file.readAll(), &data, &parseError)) {
        *error = QStringLiteral("%1 ist ungültig: %2").arg(path, parseError);
        m_fileInvalid = true;
        return LoadResult::Invalid;
    }
    setData(data);
    return LoadResult::Loaded;
}

bool ColorVote::save(const QString &path, QString *error)
{
    if (m_fileInvalid) {
        *error = QStringLiteral("%1 ist ungültig und wird nicht überschrieben").arg(path);
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        *error = QStringLiteral("%1 kann nicht geschrieben werden (%2)").arg(path, file.errorString());
        return false;
    }
    file.write(serializeColorVote(m_data));
    if (!file.commit()) {
        *error = QStringLiteral("%1 kann nicht gespeichert werden (%2)").arg(path, file.errorString());
        return false;
    }
    m_changed = false;
    return true;
}

} // namespace dss
