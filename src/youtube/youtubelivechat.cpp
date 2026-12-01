#include "youtubelivechat.h"

#include "youtubeauth.h"
#include "youtubequota.h"

#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace dss::youtube {

namespace {

// So viele Kennungen merkt er sich gegen doppelte Nachrichten.
constexpr qsizetype kSeenMax = 2000;

int httpStatus(QNetworkReply *reply)
{
    return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}

QJsonObject jsonBody(QNetworkReply *reply)
{
    return QJsonDocument::fromJson(reply->readAll()).object();
}

// Fehler der Data API: {"error": {"code": 403, "message": …, "errors": [{"reason": "quotaExceeded", …}]}}
QString errorReason(const QJsonObject &body)
{
    const QJsonObject error = body.value(QStringLiteral("error")).toObject();
    return error.value(QStringLiteral("errors")).toArray().first().toObject().value(QStringLiteral("reason")).toString();
}

QString errorMessage(const QJsonObject &body)
{
    return body.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString();
}

// Google schreibt 64-Bit-Zahlen (banDurationSeconds) als Text.
QJsonValue integerOrNull(const QJsonValue &value)
{
    if (value.isDouble())
        return qint64(value.toDouble());
    bool ok = false;
    const qint64 number = value.toString().toLongLong(&ok);
    return ok ? QJsonValue(number) : QJsonValue(QJsonValue::Null);
}

} // namespace

YouTubeLiveChat::YouTubeLiveChat(QNetworkAccessManager *network, YouTubeAuth *auth, YouTubeQuota *quota,
                                 events::EventBus *bus, QObject *parent)
    : YouTubeLiveChat(network, auth, quota, bus, Timing(), parent)
{
}

YouTubeLiveChat::YouTubeLiveChat(QNetworkAccessManager *network, YouTubeAuth *auth, YouTubeQuota *quota,
                                 events::EventBus *bus, const Timing &timing, QObject *parent)
    : QObject(parent)
    , m_network(network)
    , m_auth(auth)
    , m_quota(quota)
    , m_bus(bus)
    , m_timing(timing)
    , m_timer(new QTimer(this))
{
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, [this] { run(std::exchange(m_next, Step::None)); });
    // Angemeldet (oder erneuert), während er wartet: gleich weiter.
    connect(m_auth, &YouTubeAuth::changed, this, [this] {
        if (m_running && m_state == State::NoLogin && !m_auth->accessToken().isEmpty() && !m_reply) {
            m_retryAttempt = 0;
            m_renewed = false;
            m_timer->stop();
            run(m_liveChatId.isEmpty() ? Step::Search : Step::Poll);
        }
    });
}

YouTubeLiveChat::~YouTubeLiveChat()
{
    ++m_generation;
    if (m_reply)
        m_reply->abort();
}

void YouTubeLiveChat::setState(State state, const QString &message)
{
    if (state == m_state && message == m_message)
        return;
    m_state = state;
    m_message = message;
    emit changed();
}

void YouTubeLiveChat::start()
{
    if (m_running)
        return;
    m_running = true;
    m_retryAttempt = 0;
    m_renewed = false;
    m_onlineSubscription = m_bus->subscribe(this, {QStringLiteral("twitch.stream_online")},
                                            [this](const events::Event &) { searchNow(); });
    run(Step::Search);
}

void YouTubeLiveChat::stop()
{
    if (!m_running)
        return;
    m_running = false;
    ++m_generation;
    m_timer->stop();
    m_next = Step::None;
    if (m_reply) {
        QNetworkReply *reply = m_reply;
        m_reply = nullptr;
        reply->abort();
    }
    m_onlineSubscription.unsubscribe();
    m_liveChatId.clear();
    m_broadcastTitle.clear();
    m_pageToken.clear();
    setState(State::Off, {});
    emit changed();
}

void YouTubeLiveChat::searchNow()
{
    if (!m_running || m_state != State::Searching || m_reply)
        return;
    m_timer->stop();
    m_next = Step::None;
    run(Step::Search);
}

void YouTubeLiveChat::schedule(Step step, qint64 delayMs)
{
    m_next = step;
    m_timer->start(int(std::clamp<qint64>(delayMs, 0, std::numeric_limits<int>::max())));
}

void YouTubeLiveChat::run(Step step)
{
    if (!m_running || step == Step::None)
        return;
    if (m_auth->accessToken().isEmpty()) {
        setState(State::NoLogin, QStringLiteral("Nicht bei YouTube angemeldet. Im Dialog «Einstellungen» anmelden."));
        return;
    }
    if (step == Step::Search)
        search();
    else
        poll();
}

void YouTubeLiveChat::quotaStop(Step step)
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QDateTime reset = YouTubeQuota::nextReset(now);
    if (m_state != State::QuotaStop)
        qWarning("YouTube: Kontingent für heute aufgebraucht (%d von %d Einheiten), weiter um %s",
                 m_quota->used(now), m_quota->dailyLimit(), qPrintable(reset.toLocalTime().toString(QStringLiteral("HH:mm"))));
    setState(State::QuotaStop, QStringLiteral("Kontingent der YouTube-API für heute aufgebraucht (%1 von %2 Einheiten). "
                                              "Weiter um %3 Uhr.")
                                   .arg(m_quota->used(now))
                                   .arg(m_quota->dailyLimit())
                                   .arg(reset.toLocalTime().toString(QStringLiteral("HH:mm"))));
    // Eine Sekunde nach dem Tageswechsel, damit er sicher im neuen Tag liegt.
    schedule(step, now.msecsTo(reset) + 1000);
}

bool YouTubeLiveChat::chargeOrStop(Step step, int units)
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (!m_quota->allows(units, now)) {
        quotaStop(step);
        return false;
    }
    m_quota->charge(units, now);
    return true;
}

QNetworkReply *YouTubeLiveChat::get(const QString &path, const QUrlQuery &query)
{
    QUrl url = m_endpoints.apiUrl(path);
    url.setQuery(query);
    QNetworkRequest request(url);
    request.setRawHeader("Authorization", "Bearer " + m_auth->accessToken().toUtf8());
    request.setTransferTimeout(m_timing.requestTimeout);
    QNetworkReply *reply = m_network->get(request);
    m_reply = reply;
    return reply;
}

// --- Suche ---------------------------------------------------------------------------------------

void YouTubeLiveChat::search()
{
    if (!chargeOrStop(Step::Search, quotacost::kLiveBroadcastsList))
        return;
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("part"), QStringLiteral("snippet"));
    query.addQueryItem(QStringLiteral("broadcastStatus"), QStringLiteral("active"));
    query.addQueryItem(QStringLiteral("broadcastType"), QStringLiteral("all"));
    QNetworkReply *reply = get(QStringLiteral("/youtube/v3/liveBroadcasts"), query);
    const quint64 generation = m_generation;
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation] {
        reply->deleteLater();
        if (generation != m_generation)
            return;
        m_reply = nullptr;
        onSearchReply(reply);
    });
}

void YouTubeLiveChat::onSearchReply(QNetworkReply *reply)
{
    const int status = httpStatus(reply);
    const QJsonObject body = jsonBody(reply);
    if (status != 200) {
        handleError(reply, status, body, Step::Search);
        return;
    }
    m_renewed = false;
    m_retryAttempt = 0;
    for (const QJsonValue &value : body.value(QStringLiteral("items")).toArray()) {
        const QJsonObject snippet = value.toObject().value(QStringLiteral("snippet")).toObject();
        const QString chatId = snippet.value(QStringLiteral("liveChatId")).toString();
        if (chatId.isEmpty())
            continue;
        m_liveChatId = chatId;
        m_broadcastTitle = snippet.value(QStringLiteral("title")).toString();
        m_pageToken.clear();
        m_firstPage = true;
        qInfo("YouTube: aktiver Stream gefunden, Live-Chat wird gelesen");
        setState(State::Live, {});
        emit changed();
        poll();
        return;
    }
    if (!m_quota->allows(quotacost::kLiveBroadcastsList, QDateTime::currentDateTimeUtc())) {
        quotaStop(Step::Search);
        return;
    }
    setState(State::Searching, {});
    schedule(Step::Search, m_timing.searchInterval);
}

// --- Chat ----------------------------------------------------------------------------------------

void YouTubeLiveChat::poll()
{
    if (!chargeOrStop(Step::Poll, quotacost::kLiveChatMessagesList))
        return;
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("liveChatId"), m_liveChatId);
    query.addQueryItem(QStringLiteral("part"), QStringLiteral("snippet,authorDetails"));
    if (!m_pageToken.isEmpty())
        query.addQueryItem(QStringLiteral("pageToken"), m_pageToken);
    QNetworkReply *reply = get(QStringLiteral("/youtube/v3/liveChat/messages"), query);
    const quint64 generation = m_generation;
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation] {
        reply->deleteLater();
        if (generation != m_generation)
            return;
        m_reply = nullptr;
        onPollReply(reply);
    });
}

void YouTubeLiveChat::onPollReply(QNetworkReply *reply)
{
    const int status = httpStatus(reply);
    const QJsonObject body = jsonBody(reply);
    if (status != 200) {
        handleError(reply, status, body, Step::Poll);
        return;
    }
    m_renewed = false;
    m_retryAttempt = 0;
    const bool ended = publishItems(body.value(QStringLiteral("items")).toArray(), m_firstPage);
    m_firstPage = false;
    const QString next = body.value(QStringLiteral("nextPageToken")).toString();
    if (!next.isEmpty())
        m_pageToken = next;
    if (ended || !body.value(QStringLiteral("offlineAt")).toString().isEmpty()) {
        chatEnded("Stream beendet");
        return;
    }
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (!m_quota->allows(quotacost::kLiveChatMessagesList, now)) {
        quotaStop(Step::Poll);
        return;
    }
    setState(State::Live, {});
    const qint64 polling = body.contains(QStringLiteral("pollingIntervalMillis"))
                               ? qint64(body.value(QStringLiteral("pollingIntervalMillis")).toDouble())
                               : m_timing.minPollInterval;
    schedule(Step::Poll, m_quota->pollInterval(polling, now));
}

void YouTubeLiveChat::chatEnded(const char *reason)
{
    qInfo("YouTube: Live-Chat zu Ende (%s), Suche nach einem aktiven Stream", reason);
    m_liveChatId.clear();
    m_broadcastTitle.clear();
    m_pageToken.clear();
    setState(State::Searching, {});
    emit changed();
    schedule(Step::Search, m_timing.searchInterval);
}

bool YouTubeLiveChat::publishItems(const QJsonArray &items, bool firstPage)
{
    const QDateTime cutoff = QDateTime::currentDateTimeUtc().addSecs(-m_timing.backlogSeconds);
    bool ended = false;
    for (const QJsonValue &value : items) {
        const QJsonObject item = value.toObject();
        if (item.value(QStringLiteral("snippet")).toObject().value(QStringLiteral("type")).toString()
            == QLatin1String("chatEndedEvent")) {
            ended = true;
            continue;
        }
        const QString id = item.value(QStringLiteral("id")).toString();
        if (id.isEmpty() || m_seen.contains(id))
            continue;
        rememberId(id);
        events::Event event;
        if (!eventFromItem(item, &event))
            continue;
        // Erste Antwort: ältere Nachrichten nicht zeigen (Entscheid Lotse 13)
        if (firstPage && event.time.isValid() && event.time < cutoff)
            continue;
        m_bus->publish(event);
    }
    return ended;
}

void YouTubeLiveChat::rememberId(const QString &id)
{
    m_seen.insert(id);
    m_seenOrder.append(id);
    if (m_seenOrder.size() > kSeenMax)
        m_seen.remove(m_seenOrder.takeFirst());
}

bool YouTubeLiveChat::eventFromItem(const QJsonObject &item, events::Event *event)
{
    const QJsonObject snippet = item.value(QStringLiteral("snippet")).toObject();
    const QJsonObject author = item.value(QStringLiteral("authorDetails")).toObject();
    const QString type = snippet.value(QStringLiteral("type")).toString();
    const QString id = item.value(QStringLiteral("id")).toString();
    if (id.isEmpty())
        return false;
    QDateTime time = QDateTime::fromString(snippet.value(QStringLiteral("publishedAt")).toString(), Qt::ISODateWithMs);
    if (time.isValid())
        time = time.toUTC();

    QJsonObject data;
    if (type == QLatin1String("textMessageEvent") || type == QLatin1String("superChatEvent")) {
        const bool superChat = type == QLatin1String("superChatEvent");
        const QJsonObject superDetails = snippet.value(QStringLiteral("superChatDetails")).toObject();
        QString text = superChat ? superDetails.value(QStringLiteral("userComment")).toString()
                                 : snippet.value(QStringLiteral("textMessageDetails"))
                                       .toObject()
                                       .value(QStringLiteral("messageText"))
                                       .toString();
        if (text.isEmpty() && !superChat)
            text = snippet.value(QStringLiteral("displayMessage")).toString();
        const QString amount = superDetails.value(QStringLiteral("amountDisplayString")).toString();
        event->type = QStringLiteral("youtube.chat_message");
        data = {{QStringLiteral("message_id"), id},
                {QStringLiteral("user_id"), author.value(QStringLiteral("channelId")).toString()},
                {QStringLiteral("user_name"), author.value(QStringLiteral("displayName")).toString()},
                {QStringLiteral("text"), text},
                {QStringLiteral("is_owner"), author.value(QStringLiteral("isChatOwner")).toBool()},
                {QStringLiteral("is_moderator"), author.value(QStringLiteral("isChatModerator")).toBool()},
                {QStringLiteral("is_member"), author.value(QStringLiteral("isChatSponsor")).toBool()},
                {QStringLiteral("is_verified"), author.value(QStringLiteral("isVerified")).toBool()},
                {QStringLiteral("super_chat"), superChat && !amount.isEmpty() ? QJsonValue(amount)
                                                                              : QJsonValue(QJsonValue::Null)}};
    } else if (type == QLatin1String("messageDeletedEvent")) {
        const QString deleted = snippet.value(QStringLiteral("messageDeletedDetails"))
                                    .toObject()
                                    .value(QStringLiteral("deletedMessageId"))
                                    .toString();
        if (deleted.isEmpty())
            return false;
        event->type = QStringLiteral("youtube.message_deleted");
        data = {{QStringLiteral("message_id"), deleted}};
    } else if (type == QLatin1String("userBannedEvent")) {
        const QJsonObject details = snippet.value(QStringLiteral("userBannedDetails")).toObject();
        const QString user = details.value(QStringLiteral("bannedUserDetails"))
                                 .toObject()
                                 .value(QStringLiteral("channelId"))
                                 .toString();
        if (user.isEmpty())
            return false;
        const QString banType = details.value(QStringLiteral("banType")).toString();
        event->type = QStringLiteral("youtube.user_banned");
        data = {{QStringLiteral("user_id"), user},
                {QStringLiteral("ban_type"), banType},
                {QStringLiteral("duration_s"), banType == QLatin1String("temporary")
                                                   ? integerOrNull(details.value(QStringLiteral("banDurationSeconds")))
                                                   : QJsonValue(QJsonValue::Null)}};
    } else {
        return false;
    }
    event->origin = QStringLiteral("youtube");
    event->originId = id;
    event->time = time;
    event->data = data;
    return true;
}

// --- Fehler --------------------------------------------------------------------------------------

void YouTubeLiveChat::handleError(QNetworkReply *reply, int status, const QJsonObject &body, Step step)
{
    const QString reason = errorReason(body);
    if (status == 401 && !m_renewed) {
        m_renewed = true;
        const QPointer<YouTubeLiveChat> self(this);
        const quint64 generation = m_generation;
        m_auth->renew([self, generation, step](bool ok) {
            if (!self || generation != self->m_generation || !self->m_running)
                return;
            if (ok)
                self->run(step);
            else
                self->setState(State::NoLogin, QStringLiteral("Anmeldung bei YouTube abgelaufen. Im Dialog «Einstellungen» "
                                                              "neu anmelden."));
        });
        return;
    }
    if (reason == QLatin1String("quotaExceeded")) {
        m_quota->markExceeded(QDateTime::currentDateTimeUtc());
        quotaStop(step);
        return;
    }
    if (step == Step::Poll
        && (status == 404 || reason == QLatin1String("liveChatEnded") || reason == QLatin1String("liveChatNotFound")
            || reason == QLatin1String("liveChatDisabled"))) {
        chatEnded(reason.isEmpty() ? "HTTP 404" : qPrintable(reason));
        return;
    }
    if (status == 0 || status >= 500 || status == 429 || reason == QLatin1String("rateLimitExceeded")) {
        retry(step, status == 0 ? reply->errorString() : QStringLiteral("HTTP %1").arg(status));
        return;
    }
    // Andere Abweisungen (fehlendes Recht, falsche Anfrage): nicht schneller als die Suche erneut
    // versuchen, sonst verbraucht der Kern das Kontingent mit Fehlern.
    const QString text = errorMessage(body).isEmpty() ? reason : errorMessage(body);
    qWarning("YouTube: Anfrage abgewiesen (%d, %s)", status, qPrintable(reason));
    setState(State::Error, QStringLiteral("YouTube hat die Anfrage abgewiesen (%1, %2). Neuer Versuch in %3 s.")
                               .arg(status)
                               .arg(text)
                               .arg((m_timing.searchInterval + 999) / 1000));
    schedule(step, m_timing.searchInterval);
}

void YouTubeLiveChat::retry(Step step, const QString &cause)
{
    const double base = std::min<double>(m_timing.retryMax, m_timing.retryMin * std::pow(2.0, m_retryAttempt));
    const double jitter = 0.8 + 0.4 * QRandomGenerator::global()->generateDouble();
    const int delay = int(std::min<double>(m_timing.retryMax, base * jitter));
    if (m_retryAttempt < 30)
        ++m_retryAttempt;
    const int seconds = (delay + 999) / 1000;
    qWarning("YouTube: Live-Chat nicht erreichbar (%s), neuer Versuch in %d s", qPrintable(cause), seconds);
    setState(State::Error, QStringLiteral("YouTube nicht erreichbar (%1). Neuer Versuch in %2 s.").arg(cause).arg(seconds));
    schedule(step, delay);
}

} // namespace dss::youtube
