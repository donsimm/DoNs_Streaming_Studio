#pragma once

#include <QDate>
#include <QDateTime>

// Kontingent der YouTube Data API (P16 A11, Plan 6, «Kontingent»). Google zählt je Projekt und Tag;
// der Tag wechselt um Mitternacht Pazifikzeit (America/Los_Angeles). Der Kern zählt selbst mit, was er
// verbraucht hat (jeder Aufruf kostet, auch ein abgewiesener), hält bei 95 % der Tagesgrenze an und
// verteilt den Rest so, dass er für 8 h Stream reicht.
//
// Nur Rechnen, ohne Netz und ohne Uhr: Jede Methode bekommt die Zeit (UTC) vom Aufrufer.
//
// Quellen (A11 ohne Netz; Recherche build/vorlage-p16/recherche-apis.md, Thema 4):
//   https://developers.google.com/youtube/v3/determine_quota_cost (liveChatMessages.list 5 Einheiten
//     [belegt]; Standardgrenze 10 000 je Tag [belegt]; Listen sonst 1 Einheit, für liveBroadcasts.list
//     und channels.list [Wissen, nicht geprüft]; jeder Aufruf kostet, auch ein ungültiger [Wissen])
//   https://developers.google.com/youtube/v3/getting-started#quota (Tageswechsel um Mitternacht
//     Pazifikzeit [Wissen, nicht geprüft])

namespace dss::youtube {

// Kosten je Aufruf in Einheiten.
namespace quotacost {
inline constexpr int kLiveBroadcastsList = 1; // [Wissen]
inline constexpr int kLiveChatMessagesList = 5; // [belegt]
inline constexpr int kChannelsList = 1;       // [Wissen], Anmeldung (YouTubeAuth::fetchChannel)
} // namespace quotacost

class YouTubeQuota
{
public:
    static constexpr int kDefaultDailyLimit = 10000;
    // Anhalten bei diesem Anteil der Tagesgrenze (in Prozent).
    static constexpr int kStopPercent = 95;
    // So lange soll der Rest reichen (Plan 6: «für 8 h Stream»).
    static constexpr qint64 kStreamMs = 8LL * 60 * 60 * 1000;

    explicit YouTubeQuota(int dailyLimit = kDefaultDailyLimit);

    // Grenzen kleiner als 1 gelten als 1.
    void setDailyLimit(int limit);
    int dailyLimit() const { return m_limit; }
    // Ab hier hält der Kern an (95 % der Grenze, abgerundet).
    int stopAt() const;

    // Tag von Google zum Zeitpunkt now (UTC).
    static QDate pacificDay(const QDateTime &now);
    // Nächster Tageswechsel nach now, in UTC.
    static QDateTime nextReset(const QDateTime &now);

    void charge(int units, const QDateTime &now);
    // Verbrauch des Tages von now (0 nach dem Tageswechsel).
    int used(const QDateTime &now) const;
    // Google hat quotaExceeded gemeldet: bis zum Tageswechsel nichts mehr.
    void markExceeded(const QDateTime &now);
    // Angehalten: 95 % erreicht oder quotaExceeded von Google, beides nur bis zum Tageswechsel.
    bool stopped(const QDateTime &now) const;
    // Ein Aufruf mit diesen Kosten bliebe unter der Grenze von 95 %.
    bool allows(int units, const QDateTime &now) const;

    // Abstand bis zur nächsten Abfrage des Chats in ms: max(pollingIntervalMillis von Google, Abstand,
    // mit dem das Restkontingent bis 95 % für 8 h reicht). Wechselt der Tag früher, reicht der Rest bis
    // dahin (danach gibt es neues Kontingent).
    qint64 pollInterval(qint64 pollingIntervalMillis, const QDateTime &now) const;

    // Für das Ablegen über einen Neustart (A12): Tag und Verbrauch.
    QDate day() const { return m_day; }
    bool exceededFlag() const { return m_exceeded; }
    void restore(const QDate &day, int used, bool exceeded);

private:
    void roll(const QDateTime &now);
    bool sameDay(const QDateTime &now) const { return m_day.isValid() && m_day == pacificDay(now); }

    int m_limit;
    QDate m_day;
    int m_used = 0;
    bool m_exceeded = false;
};

} // namespace dss::youtube
