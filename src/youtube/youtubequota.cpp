#include "youtubequota.h"

#include <QTimeZone>

#include <algorithm>

namespace dss::youtube {

namespace {

// Zeitzone von Google für den Tageswechsel. Fehlen die Zeitzonendaten des Systems, gilt die
// Winterzeit (UTC−8): Der Tag wechselt dann im Sommer eine Stunde zu spät, der Kern hält eher zu früh
// als zu spät an.
QTimeZone pacific()
{
    static const QTimeZone zone = [] {
        QTimeZone z(QByteArrayLiteral("America/Los_Angeles"));
        return z.isValid() ? z : QTimeZone::fromSecondsAheadOfUtc(-8 * 3600);
    }();
    return zone;
}

} // namespace

YouTubeQuota::YouTubeQuota(int dailyLimit)
    : m_limit(std::max(1, dailyLimit))
{
}

void YouTubeQuota::setDailyLimit(int limit)
{
    m_limit = std::max(1, limit);
}

int YouTubeQuota::stopAt() const
{
    return int(qint64(m_limit) * kStopPercent / 100);
}

QDate YouTubeQuota::pacificDay(const QDateTime &now)
{
    return now.toTimeZone(pacific()).date();
}

QDateTime YouTubeQuota::nextReset(const QDateTime &now)
{
    const QDate tomorrow = pacificDay(now).addDays(1);
    return QDateTime(tomorrow, QTime(0, 0), pacific()).toUTC();
}

void YouTubeQuota::roll(const QDateTime &now)
{
    if (sameDay(now))
        return;
    m_day = pacificDay(now);
    m_used = 0;
    m_exceeded = false;
}

void YouTubeQuota::charge(int units, const QDateTime &now)
{
    roll(now);
    m_used += std::max(0, units);
}

int YouTubeQuota::used(const QDateTime &now) const
{
    return sameDay(now) ? m_used : 0;
}

void YouTubeQuota::markExceeded(const QDateTime &now)
{
    roll(now);
    m_exceeded = true;
}

bool YouTubeQuota::stopped(const QDateTime &now) const
{
    if (!sameDay(now))
        return false;
    return m_exceeded || m_used >= stopAt();
}

bool YouTubeQuota::allows(int units, const QDateTime &now) const
{
    if (stopped(now))
        return false;
    return used(now) + units <= stopAt();
}

qint64 YouTubeQuota::pollInterval(qint64 pollingIntervalMillis, const QDateTime &now) const
{
    const qint64 floor = std::max<qint64>(0, pollingIntervalMillis);
    const int calls = (stopAt() - used(now)) / quotacost::kLiveChatMessagesList;
    if (calls <= 0)
        return std::max(floor, now.msecsTo(nextReset(now)));
    const qint64 horizon = std::min(kStreamMs, now.msecsTo(nextReset(now)));
    return std::max(floor, horizon / calls);
}

void YouTubeQuota::restore(const QDate &day, int used, bool exceeded)
{
    m_day = day;
    m_used = std::max(0, used);
    m_exceeded = exceeded;
}

} // namespace dss::youtube
