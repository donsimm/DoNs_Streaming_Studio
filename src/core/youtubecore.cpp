// P16 A12: Anbindung an YouTube im Kern (Plan P16, 6.). YouTubeCore nur mit DSS_CORE_YOUTUBE; die
// Methoden von CoreService für youtube_status, youtube_login_* und das Client Secret immer (ohne
// YouTube: enabled false bzw. abgewiesen), docs/08-kern-schnittstelle.md, «YouTube».

#include "coreservice.h"

#include "protocol.h"
#if DSS_CORE_YOUTUBE
#include "secretstore.h"
#include "youtubeauth.h"
#include "youtubecore.h"
#include "youtubelivechat.h"
#endif

#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QSaveFile>
#include <QTimer>
#include <QUuid>

#if DSS_CORE_YOUTUBE

using dss::youtube::YouTubeAuth;
using dss::youtube::YouTubeLiveChat;

namespace {

constexpr char kQuotaFile[] = "/youtube-kontingent.json";

} // namespace

YouTubeCore::YouTubeCore(dss::events::EventBus *bus, const Options &options, QObject *parent)
    : QObject(parent)
    , m_options(options)
    , m_network(new QNetworkAccessManager(this))
    , m_quotaTimer(new QTimer(this))
{
    const QString dir = options.settingsDir + QLatin1Char('/');
    m_tokenStore = std::make_unique<dss::SecretStore>(dir + QStringLiteral("youtube-token.cred"),
                                                      QStringLiteral("dss-youtube-token"),
                                                      dss::SecretStore::Labels{QStringLiteral("YouTube-Anmeldung"),
                                                                               QStringLiteral("Anmeldung")},
                                                      options.credsProgram);
    m_secretStore = std::make_unique<dss::SecretStore>(dir + QStringLiteral("youtube-client-secret.cred"),
                                                       QStringLiteral("dss-youtube-client-secret"),
                                                       dss::SecretStore::Labels{QStringLiteral("YouTube-Client-Secret"),
                                                                                QStringLiteral("Client Secret")},
                                                       options.credsProgram);
    m_auth = new YouTubeAuth(m_network, m_tokenStore.get(), this);
    m_auth->setEndpoints(options.endpoints);
    m_chat = new YouTubeLiveChat(m_network, m_auth, &m_quota, bus, this);
    m_chat->setEndpoints(options.endpoints);
    loadQuota();

    // channels.list der Anmeldung zählt zum Kontingent (A11, Notiz für A12)
    connect(m_auth, &YouTubeAuth::quotaUsed, this, [this](int units) {
        m_quota.charge(units, QDateTime::currentDateTimeUtc());
        onChanged();
    });
    connect(m_auth, &YouTubeAuth::changed, this, &YouTubeCore::onChanged);
    connect(m_chat, &YouTubeLiveChat::changed, this, &YouTubeCore::onChanged);
    // Abfragen buchen ohne Änderung des Zustands: Verbrauch alle kQuotaCheckMs prüfen.
    m_quotaTimer->setInterval(kQuotaCheckMs);
    connect(m_quotaTimer, &QTimer::timeout, this, &YouTubeCore::checkQuota);
    m_quotaTimer->start();
}

YouTubeCore::~YouTubeCore()
{
    flush();
    // Zuerst alles, was die Ablagen und das Kontingent benutzt; die Ablagen (unique_ptr) danach.
    m_chat->disconnect(this);
    m_auth->disconnect(this);
    delete m_chat;
    delete m_auth;
}

void YouTubeCore::configure(bool enabled, const QString &clientId, int dailyLimit)
{
    if (dailyLimit != m_quota.dailyLimit()) {
        m_quota.setDailyLimit(dailyLimit);
        emit changed();
    }
    if (enabled == m_enabled && clientId == m_clientId)
        return;
    const bool clientIdChanged = clientId != m_clientId;
    m_enabled = enabled;
    m_clientId = clientId;
    const bool run = enabled && !clientId.isEmpty();
    if (m_active && (!run || clientIdChanged))
        deactivate();
    if (run && !m_active)
        activate();
    emit changed();
}

void YouTubeCore::activate()
{
    m_active = true;
    const quint64 generation = ++m_generation;
    qInfo("YouTube: eingeschaltet");
    const auto start = [this] {
        m_auth->setClientId(m_clientId);
        m_auth->setClientSecret(m_clientSecret);
        m_auth->load();
        m_chat->start();
        emit changed();
    };
    if (!m_secretStore->isSet()) {
        m_clientSecret.clear();
        start();
        return;
    }
    const QPointer<YouTubeCore> self(this);
    m_secretStore->read([self, generation, start](const std::optional<QString> &secret) {
        if (!self || generation != self->m_generation)
            return;
        if (!secret)
            qWarning("YouTube: Client Secret nicht lesbar, weiter ohne");
        self->m_clientSecret = secret.value_or(QString());
        start();
    });
}

void YouTubeCore::deactivate()
{
    m_active = false;
    ++m_generation;
    m_chat->stop();
    m_auth->unload();
    qInfo("YouTube: ausgeschaltet");
}

bool YouTubeCore::clientSecretSet() const
{
    return m_secretStore->isSet();
}

void YouTubeCore::writeClientSecret(const QString &secret, std::function<void(const QString &)> done)
{
    const QPointer<YouTubeCore> self(this);
    m_secretStore->write(secret, [self, secret, done](const QString &error) {
        if (self && error.isEmpty()) {
            qInfo("YouTube: Client Secret verschlüsselt gespeichert");
            self->m_clientSecret = secret;
            self->m_auth->setClientSecret(secret);
            emit self->changed();
        }
        done(error);
    });
}

bool YouTubeCore::removeClientSecret(QString *error)
{
    if (!m_secretStore->remove(error))
        return false;
    qInfo("YouTube: Client Secret gelöscht");
    m_clientSecret.clear();
    m_auth->setClientSecret(QString());
    emit changed();
    return true;
}

QString YouTubeCore::startLogin()
{
    if (!m_active)
        return QStringLiteral("YouTube ist aus oder die Client-ID fehlt.");
    qInfo("YouTube: Anmeldung gestartet");
    m_auth->startLogin();
    return {};
}

QString YouTubeCore::cancelLogin()
{
    if (!m_active)
        return QStringLiteral("YouTube ist aus oder die Client-ID fehlt.");
    m_auth->cancelLogin();
    return {};
}

QString YouTubeCore::logout()
{
    // Auch bei ausgeschaltetem YouTube: Die Datei wird gelöscht (wie bei Twitch).
    m_auth->logout();
    return {};
}

void YouTubeCore::loadQuota()
{
    if (m_options.dataDir.isEmpty())
        return;
    QFile file(m_options.dataDir + QLatin1String(kQuotaFile));
    if (!file.exists())
        return;
    QJsonParseError parseError;
    const QJsonObject o =
        file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll(), &parseError).object() : QJsonObject();
    const QDate day = QDate::fromString(o.value(QStringLiteral("day")).toString(), Qt::ISODate);
    const int used = o.value(QStringLiteral("used")).toInt(-1);
    if (!day.isValid() || used < 0) {
        qWarning("YouTube: %s nicht lesbar, Verbrauch beginnt bei 0", kQuotaFile + 1);
        return;
    }
    const bool exceeded = o.value(QStringLiteral("quota_exceeded")).toBool();
    m_quota.restore(day, used, exceeded);
    m_savedDay = day;
    m_savedUsed = used;
    m_savedExceeded = exceeded;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    qInfo("YouTube: Kontingent heute %d Einheiten verbraucht (%s)", m_quota.used(now), kQuotaFile + 1);
}

void YouTubeCore::flush()
{
    if (m_options.dataDir.isEmpty())
        return;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QDate day = dss::youtube::YouTubeQuota::pacificDay(now);
    // Nur den Tag von Google ablegen, an dem gezählt wurde; nach dem Tageswechsel gibt es nichts.
    if (m_quota.day() != day)
        return;
    const int used = m_quota.used(now);
    const bool exceeded = m_quota.exceededFlag();
    if (day == m_savedDay && used == m_savedUsed && exceeded == m_savedExceeded)
        return;
    QSaveFile file(m_options.dataDir + QLatin1String(kQuotaFile));
    const QJsonObject o{{QStringLiteral("day"), day.toString(Qt::ISODate)},
                        {QStringLiteral("used"), used},
                        {QStringLiteral("quota_exceeded"), exceeded}};
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(o).toJson()) < 0 || !file.commit()) {
        qWarning("YouTube: %s nicht geschrieben: %s", kQuotaFile + 1, qPrintable(file.errorString()));
        return;
    }
    m_savedDay = day;
    m_savedUsed = used;
    m_savedExceeded = exceeded;
    m_savedAt = now;
}

void YouTubeCore::onChanged()
{
    flush();
    m_reportedUsed = m_quota.used(QDateTime::currentDateTimeUtc());
    emit changed();
}

void YouTubeCore::checkQuota()
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const int used = m_quota.used(now);
    if (used == m_reportedUsed)
        return;
    if (!m_savedAt.isValid() || m_savedAt.msecsTo(now) >= kQuotaSaveMs)
        flush();
    m_reportedUsed = used;
    emit changed();
}

#endif // DSS_CORE_YOUTUBE

// --- CoreService: YouTube --------------------------------------------------------------------------

#if DSS_CORE_YOUTUBE
void CoreService::setYouTubeService(YouTubeCore *youtube)
{
    m_youtube = youtube;
    connect(youtube, &YouTubeCore::changed, this, &CoreService::onYouTubeChanged);
    applyYouTubeSettings();
    onYouTubeChanged();
}
#endif

void CoreService::applyYouTubeSettings()
{
#if DSS_CORE_YOUTUBE
    if (!m_youtube || !m_settings)
        return;
    const dss::CoreSettings s = m_settings->settings();
    m_youtube->configure(s.youtubeEnabled, s.youtubeClientId, s.youtubeQuota);
#endif
}

void CoreService::onYouTubeChanged()
{
#if DSS_CORE_YOUTUBE
    // Knopf «YouTube» (Entscheid A12): grau aus, ohne Client-ID oder nicht angemeldet; orange, solange
    // die Anmeldung geprüft wird; grün angemeldet mit Suche oder Live-Chat; rot bei abgelaufener
    // Anmeldung, Fehler oder angehaltenem Kontingent.
    dss::ConnectionState shown = dss::ConnectionState::Off;
    if (m_youtube && m_youtube->isActive()) {
        switch (m_youtube->auth()->state()) {
        case YouTubeAuth::State::Off:
            shown = dss::ConnectionState::Off;
            break;
        case YouTubeAuth::State::Checking:
            shown = dss::ConnectionState::Connecting;
            break;
        case YouTubeAuth::State::Expired:
        case YouTubeAuth::State::Error:
            shown = dss::ConnectionState::Error;
            break;
        case YouTubeAuth::State::Ok:
            switch (m_youtube->chat()->state()) {
            case YouTubeLiveChat::State::Searching:
            case YouTubeLiveChat::State::Live:
                shown = dss::ConnectionState::Connected;
                break;
            case YouTubeLiveChat::State::QuotaStop:
            case YouTubeLiveChat::State::Error:
                shown = dss::ConnectionState::Error;
                break;
            case YouTubeLiveChat::State::NoLogin:
                shown = dss::ConnectionState::Connecting;
                break;
            case YouTubeLiveChat::State::Off:
                shown = dss::ConnectionState::Off;
                break;
            }
            break;
        }
    }
    if (m_connectionStates.value(dss::Connection::YouTube) != shown) {
        m_connectionStates.insert(dss::Connection::YouTube, shown);
        broadcast(dss::connectionsMessage(m_connectionStates));
    }
#endif
    if (const QJsonObject status = youtubeStatusMessage(); status != m_lastYouTubeStatus) {
        m_lastYouTubeStatus = status;
        broadcast(status);
    }
}

QJsonObject CoreService::youtubeStatusMessage() const
{
    dss::YouTubeStatusInfo info;
#if DSS_CORE_YOUTUBE
    if (m_youtube) {
        info.enabled = true;
        const YouTubeAuth *auth = m_youtube->auth();
        switch (auth->state()) {
        case YouTubeAuth::State::Off:
            info.accountState = QStringLiteral("off");
            break;
        case YouTubeAuth::State::Checking:
            info.accountState = QStringLiteral("checking");
            break;
        case YouTubeAuth::State::Ok:
            info.accountState = QStringLiteral("ok");
            break;
        case YouTubeAuth::State::Expired:
            info.accountState = QStringLiteral("expired");
            break;
        case YouTubeAuth::State::Error:
            info.accountState = QStringLiteral("error");
            break;
        }
        info.accountMessage = auth->message();
        info.channelId = auth->channelId();
        info.channelTitle = auth->channelTitle();
        if (const auto pending = auth->pending())
            info.loginPending = dss::YouTubeLoginPending{pending->authorizationUrl.toString(QUrl::FullyEncoded),
                                                         pending->expiresAt};
        const YouTubeLiveChat *chat = m_youtube->chat();
        static const char *const kChatStates[] = {"off", "no_login", "searching", "live", "quota_stop", "error"};
        info.chatState = QString::fromLatin1(kChatStates[static_cast<int>(chat->state())]);
        info.chatMessage = chat->message();
        info.broadcastTitle = chat->broadcastTitle();
        const QDateTime now = QDateTime::currentDateTimeUtc();
        const dss::youtube::YouTubeQuota &quota = m_youtube->quota();
        info.quotaUsed = quota.used(now);
        info.quotaLimit = quota.dailyLimit();
        info.quotaStopAt = quota.stopAt();
        info.quotaStopped = quota.stopped(now);
        info.quotaResetAt = dss::youtube::YouTubeQuota::nextReset(now);
        return dss::youtubeStatusMessage(info);
    }
#endif
    info.accountMessage = QStringLiteral("Kern ohne Anbindung an YouTube gebaut");
    return dss::youtubeStatusMessage(info);
}

void CoreService::handleYouTubeRequest(QLocalSocket *socket, const QJsonObject &message)
{
    const QString type = dss::messageType(message);
    qint64 requestId = 0;
    QString error;
    if (!dss::parseYouTubeRequest(message, &requestId, &error)) {
        sendError(socket, dss::err::kInvalidMessage, error, type);
        return;
    }
#if DSS_CORE_YOUTUBE
    if (m_youtube) {
        if (type == QLatin1String(dss::msg::kYouTubeLoginStart))
            error = m_youtube->startLogin();
        else if (type == QLatin1String(dss::msg::kYouTubeLoginCancel))
            error = m_youtube->cancelLogin();
        else
            error = m_youtube->logout();
    } else
#endif
    {
        error = QStringLiteral("Kern ohne Anbindung an YouTube gebaut.");
    }
    if (!error.isEmpty()) {
        qWarning("YouTube: %s abgelehnt: %s", qPrintable(type), qPrintable(error));
        send(socket, dss::changeResultMessage({requestId, false, QUuid(), QString::fromLatin1(dss::err::kRejected), error}));
        return;
    }
    send(socket, dss::changeResultMessage({requestId, true, QUuid(), QString(), QString()}));
}

bool CoreService::youtubeClientSecretSet() const
{
#if DSS_CORE_YOUTUBE
    return m_youtube && m_youtube->clientSecretSet();
#else
    return false;
#endif
}

void CoreService::writeYouTubeSecret(QLocalSocket *socket, const dss::SettingsUpdate &update, bool passwordChanged,
                                     bool secretChanged)
{
#if DSS_CORE_YOUTUBE
    if (update.youtubeClientSecret && m_youtube) {
        const auto reject = [this](QLocalSocket *target, qint64 requestId, const QString &text) {
            qWarning("Einstellungen abgelehnt: %s", qPrintable(text));
            if (target)
                send(target, dss::changeResultMessage({requestId, false, QUuid(),
                                                       QString::fromLatin1(dss::err::kRejected), text}));
        };
        if (update.youtubeClientSecret->isEmpty()) {
            QString error;
            if (!m_youtube->removeClientSecret(&error)) {
                reject(socket, update.requestId, error);
                return;
            }
            finishSettingsUpdate(socket, update, passwordChanged, true);
            return;
        }
        // systemd-creds läuft als eigener Prozess: Die Antwort kommt später.
        QPointer<QLocalSocket> target(socket);
        m_youtube->writeClientSecret(*update.youtubeClientSecret,
                                     [this, target, update, passwordChanged, reject](const QString &failure) {
                                         QLocalSocket *connected =
                                             target && m_clients.contains(target.data()) ? target.data() : nullptr;
                                         if (!failure.isEmpty()) {
                                             reject(connected, update.requestId, failure);
                                             return;
                                         }
                                         finishSettingsUpdate(connected, update, passwordChanged, true);
                                     });
        return;
    }
#endif
    finishSettingsUpdate(socket, update, passwordChanged, secretChanged);
}
