#include "youtubeauth.h"

#include "secretstore.h"
#include "youtubequota.h"

#include <QCryptographicHash>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrlQuery>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace dss::youtube {

namespace {

// Anfrage des Browsers an 127.0.0.1: grösser ist sie nie (nur Kopfzeilen, Code und state).
constexpr qsizetype kMaxLoopbackRequest = 16 * 1024;
// So lange darf eine Verbindung an 127.0.0.1 offen bleiben, ohne eine ganze Anfrage zu schicken.
constexpr int kLoopbackSocketTimeoutMs = 10000;

int httpStatus(QNetworkReply *reply)
{
    return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}

QJsonObject jsonBody(QNetworkReply *reply)
{
    return QJsonDocument::fromJson(reply->readAll()).object();
}

// Fehlerwort von Google: {"error": "invalid_grant", …} beim Token, {"error": {"message": …}} bei der
// Data API. Enthält nie ein Geheimnis.
QString errorText(const QJsonObject &body)
{
    const QJsonValue error = body.value(QStringLiteral("error"));
    if (error.isString())
        return error.toString();
    return error.toObject().value(QStringLiteral("message")).toString();
}

// Zufällige Zeichen aus den in RFC 7636 erlaubten (unreserved), aus der Quelle des Systems.
QString randomString(int length)
{
    static const QLatin1StringView chars("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~");
    QString result;
    result.reserve(length);
    for (int i = 0; i < length; ++i)
        result.append(chars.at(QRandomGenerator::system()->bounded(int(chars.size()))));
    return result;
}

QByteArray page(int status, const QString &text)
{
    const QByteArray body = "<!DOCTYPE html><html lang=\"de\"><head><meta charset=\"utf-8\"><title>DoNs Streaming "
                            "Studio</title></head><body><p>"
                            + text.toHtmlEscaped().toUtf8() + "</p></body></html>";
    const QByteArray reason = status == 200 ? "OK" : status == 404 ? "Not Found" : "Bad Request";
    return "HTTP/1.1 " + QByteArray::number(status) + ' ' + reason
           + "\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: " + QByteArray::number(body.size())
           + "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n" + body;
}

void respond(QTcpSocket *socket, int status, const QString &text)
{
    socket->write(page(status, text));
    socket->disconnectFromHost();
}

} // namespace

QString readonlyScope()
{
    // https://developers.google.com/youtube/v3/guides/auth/installed-apps (Liste der Rechte), [Wissen]
    return QStringLiteral("https://www.googleapis.com/auth/youtube.readonly");
}

YouTubeAuth::YouTubeAuth(QNetworkAccessManager *network, SecretStore *store, QObject *parent)
    : YouTubeAuth(network, store, Timing(), parent)
{
}

YouTubeAuth::YouTubeAuth(QNetworkAccessManager *network, SecretStore *store, const Timing &timing, QObject *parent)
    : QObject(parent)
    , m_network(network)
    , m_store(store)
    , m_timing(timing)
    , m_loginTimer(new QTimer(this))
    , m_refreshTimer(new QTimer(this))
    , m_retryTimer(new QTimer(this))
{
    m_loginTimer->setSingleShot(true);
    m_refreshTimer->setSingleShot(true);
    m_retryTimer->setSingleShot(true);
    connect(m_loginTimer, &QTimer::timeout, this, &YouTubeAuth::loginExpired);
    connect(m_refreshTimer, &QTimer::timeout, this, &YouTubeAuth::refresh);
    connect(m_retryTimer, &QTimer::timeout, this, [this] {
        const std::function<void()> action = std::move(m_retryAction);
        m_retryAction = nullptr;
        if (action)
            action();
    });
}

YouTubeAuth::~YouTubeAuth()
{
    stopLoopback();
}

void YouTubeAuth::setState(State state, const QString &message)
{
    if (state == m_state && message == m_message)
        return;
    m_state = state;
    m_message = message;
    emit changed();
}

// Zustand nach einer gescheiterten oder abgebrochenen Anmeldung: Ein vorhandenes Token bleibt gültig.
YouTubeAuth::State YouTubeAuth::stateWithoutLogin(State fallback) const
{
    return m_token.accessToken.isEmpty() ? fallback : m_state;
}

QString YouTubeAuth::scopeMessage() const
{
    if (m_token.scopes.contains(readonlyScope()))
        return {};
    return QStringLiteral("Recht «YouTube lesen» fehlt. Neu anmelden und alles erlauben.");
}

QString YouTubeAuth::accessToken() const
{
    return m_state == State::Expired ? QString() : m_token.accessToken;
}

QNetworkReply *YouTubeAuth::postForm(const QString &path, const QList<std::pair<QString, QString>> &fields)
{
    QNetworkRequest request(m_endpoints.oauthUrl(path));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/x-www-form-urlencoded"));
    request.setTransferTimeout(m_timing.requestTimeout);
    QByteArray body;
    for (const auto &[name, value] : fields) {
        if (!body.isEmpty())
            body += '&';
        body += QUrl::toPercentEncoding(name) + '=' + QUrl::toPercentEncoding(value);
    }
    return m_network->post(request, body);
}

void YouTubeAuth::stopTimers()
{
    m_refreshTimer->stop();
    m_retryTimer->stop();
    m_retryAction = nullptr;
}

void YouTubeAuth::scheduleTimers()
{
    if (m_token.accessToken.isEmpty())
        return;
    // Frühestens nach der halben Lebensdauer: Ist sie kürzer als die Reserve, erneuert der Kern sonst
    // gleich wieder und fragt Google in einer Schleife.
    const qint64 lifetime = QDateTime::currentDateTimeUtc().msecsTo(m_token.expiresAt);
    const qint64 untilRefresh = std::max(lifetime - m_timing.refreshMargin, lifetime / 2);
    m_refreshTimer->start(int(std::clamp<qint64>(untilRefresh, 0, std::numeric_limits<int>::max())));
}

void YouTubeAuth::scheduleRetry(std::function<void()> action)
{
    const double base = std::min<double>(m_timing.retryMax, m_timing.retryMin * std::pow(2.0, m_retryAttempt));
    const double jitter = 0.8 + 0.4 * QRandomGenerator::global()->generateDouble();
    const int delay = int(std::min<double>(m_timing.retryMax, base * jitter));
    if (m_retryAttempt < 30)
        ++m_retryAttempt;
    m_retryAction = std::move(action);
    m_retryTimer->start(delay);
}

void YouTubeAuth::networkProblem(QNetworkReply *reply, std::function<void()> retry)
{
    const int status = httpStatus(reply);
    const QString cause = status == 0 ? reply->errorString() : QStringLiteral("HTTP %1").arg(status);
    scheduleRetry(std::move(retry));
    const int seconds = (m_retryTimer->remainingTime() + 999) / 1000;
    qWarning("YouTube: Google nicht erreichbar (%s), neuer Versuch in %d s", qPrintable(cause), seconds);
    setState(State::Error, QStringLiteral("Google nicht erreichbar (%1). Neuer Versuch in %2 s.").arg(cause).arg(seconds));
}

// --- Laden ---------------------------------------------------------------------------------------

void YouTubeAuth::load()
{
    if (!m_store->isSet()) {
        setState(State::Off, QString());
        return;
    }
    setState(State::Checking, QString());
    const quint64 generation = m_generation;
    const QPointer<YouTubeAuth> self(this);
    m_store->read([self, generation](const std::optional<QString> &value) {
        if (!self || generation != self->m_generation)
            return;
        if (value && value->isEmpty()) {
            self->setState(State::Off, QString());
            return;
        }
        const std::optional<Token> token = value ? tokenFromJson(value->toUtf8()) : std::nullopt;
        if (!token) {
            qWarning("YouTube: gespeicherte Anmeldung nicht lesbar");
            self->setState(State::Error, QStringLiteral("Gespeicherte Anmeldung bei YouTube nicht lesbar. "
                                                        "Im Dialog «Einstellungen» neu anmelden."));
            return;
        }
        self->m_token = *token;
        emit self->changed();
        if (QDateTime::currentDateTimeUtc().msecsTo(self->m_token.expiresAt) <= self->m_timing.refreshMargin) {
            self->refresh();
            return;
        }
        self->setState(State::Ok, self->scopeMessage());
        self->scheduleTimers();
    });
}

// --- Anmeldung über Loopback ---------------------------------------------------------------------

void YouTubeAuth::stopLoopback()
{
    if (m_loopback) {
        m_loopback->close();
        m_loopback->deleteLater();
        m_loopback = nullptr;
    }
}

void YouTubeAuth::stopLogin()
{
    m_loginTimer->stop();
    stopLoopback();
    if (m_loginReply) {
        QNetworkReply *reply = m_loginReply;
        m_loginReply = nullptr;
        reply->abort();
    }
    m_pending.reset();
    m_redirectUri.clear();
    m_codeVerifier.clear();
    m_oauthState.clear();
    m_newToken.reset();
}

void YouTubeAuth::startLogin()
{
    stopLogin();
    if (m_clientId.isEmpty()) {
        setState(stateWithoutLogin(State::Error), QStringLiteral("Client-ID fehlt. Zuerst die Client-ID eintragen."));
        return;
    }
    m_loopback = new QTcpServer(this);
    connect(m_loopback, &QTcpServer::newConnection, this, &YouTubeAuth::onLoopbackConnection);
    // Nur 127.0.0.1 (nicht localhost, nicht ::1), Port vom System (RFC 8252, 7.3).
    if (!m_loopback->listen(QHostAddress::LocalHost, 0)) {
        const QString cause = m_loopback->errorString();
        stopLoopback();
        qWarning("YouTube: kein Port auf 127.0.0.1 (%s)", qPrintable(cause));
        setState(stateWithoutLogin(State::Error),
                 QStringLiteral("Anmeldung bei YouTube nicht gestartet (kein Port auf 127.0.0.1: %1).").arg(cause));
        return;
    }
    const quint16 port = m_loopback->serverPort();
    m_redirectUri = QStringLiteral("http://127.0.0.1:%1").arg(port);
    m_codeVerifier = randomString(64);
    m_oauthState = randomString(32);
    const QByteArray challenge = QCryptographicHash::hash(m_codeVerifier.toLatin1(), QCryptographicHash::Sha256)
                                     .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);

    const QList<std::pair<QString, QString>> fields{
        {QStringLiteral("client_id"), m_clientId},
        {QStringLiteral("redirect_uri"), m_redirectUri},
        {QStringLiteral("response_type"), QStringLiteral("code")},
        {QStringLiteral("scope"), readonlyScope()},
        {QStringLiteral("code_challenge"), QString::fromLatin1(challenge)},
        {QStringLiteral("code_challenge_method"), QStringLiteral("S256")},
        {QStringLiteral("state"), m_oauthState},
        // Refresh-Token verlangen; prompt=consent, damit Google es auch bei einer zweiten Anmeldung
        // schickt ([Wissen], native-app und web-server, vor der echten Anmeldung prüfen).
        {QStringLiteral("access_type"), QStringLiteral("offline")},
        {QStringLiteral("prompt"), QStringLiteral("consent")},
    };
    QByteArray query;
    for (const auto &[name, value] : fields) {
        if (!query.isEmpty())
            query += '&';
        query += QUrl::toPercentEncoding(name) + '=' + QUrl::toPercentEncoding(value);
    }
    QUrl url = m_endpoints.accountsUrl(QStringLiteral("/o/oauth2/v2/auth"));
    url.setQuery(QString::fromLatin1(query), QUrl::StrictMode);

    m_pending = Pending{url, QDateTime::currentDateTimeUtc().addMSecs(m_timing.loginTimeout)};
    m_loginTimer->start(m_timing.loginTimeout);
    qInfo("YouTube: Anmeldung gestartet, Rückmeldung auf 127.0.0.1:%u, gültig %d s", unsigned(port),
          m_timing.loginTimeout / 1000);
    setState(stateWithoutLogin(State::Off), QString());
    emit changed();
}

void YouTubeAuth::cancelLogin()
{
    if (!m_pending && !m_loginReply)
        return;
    stopLogin();
    qInfo("YouTube: Anmeldung abgebrochen");
    emit changed();
}

void YouTubeAuth::loginExpired()
{
    stopLogin();
    qInfo("YouTube: Anmeldung abgelaufen");
    setState(stateWithoutLogin(State::Off), QStringLiteral("Anmeldung nicht abgeschlossen (Zeit abgelaufen), neu anmelden."));
    emit changed();
}

void YouTubeAuth::onLoopbackConnection()
{
    while (QTcpSocket *socket = m_loopback->nextPendingConnection()) {
        // Eigener Elternteil: Die Antwort an den Browser geht noch hinaus, wenn der Server schon zu ist.
        socket->setParent(this);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { onLoopbackData(socket); });
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QObject::destroyed, this, [this, socket] { m_loopbackBuffers.remove(socket); });
        QTimer::singleShot(kLoopbackSocketTimeoutMs, socket, [socket] { socket->abort(); });
    }
}

void YouTubeAuth::onLoopbackData(QTcpSocket *socket)
{
    QByteArray &buffer = m_loopbackBuffers[socket];
    buffer += socket->readAll();
    if (buffer.size() > kMaxLoopbackRequest) {
        m_loopbackBuffers.remove(socket);
        socket->abort();
        return;
    }
    if (!buffer.contains("\r\n\r\n"))
        return;
    const QList<QByteArray> requestLine = buffer.left(buffer.indexOf("\r\n")).split(' ');
    m_loopbackBuffers.remove(socket);
    if (requestLine.size() < 3 || requestLine.at(0) != "GET") {
        respond(socket, 400, QStringLiteral("Unbekannte Anfrage."));
        return;
    }
    const QUrl target(QString::fromLatin1(requestLine.at(1)));
    if (!m_pending || (!target.path().isEmpty() && target.path() != QLatin1String("/"))) {
        respond(socket, 404, QStringLiteral("Nicht gefunden."));
        return;
    }
    const QUrlQuery query(target);
    if (query.queryItemValue(QStringLiteral("state"), QUrl::FullyDecoded) != m_oauthState) {
        // Nicht von dieser Anmeldung: nichts tun, weiter auf die richtige Antwort warten.
        qWarning("YouTube: Rückmeldung auf 127.0.0.1 passt nicht zur Anmeldung, nicht beachtet");
        respond(socket, 400, QStringLiteral("Diese Antwort passt nicht zur laufenden Anmeldung."));
        return;
    }
    const QString error = query.queryItemValue(QStringLiteral("error"), QUrl::FullyDecoded);
    if (!error.isEmpty()) {
        respond(socket, 200, QStringLiteral("Anmeldung bei YouTube abgelehnt. Dieses Fenster kann geschlossen werden."));
        stopLogin();
        qWarning("YouTube: Anmeldung abgelehnt (%s)", qPrintable(error));
        setState(stateWithoutLogin(State::Error), QStringLiteral("Anmeldung bei YouTube abgelehnt (%1).").arg(error));
        emit changed();
        return;
    }
    const QString code = query.queryItemValue(QStringLiteral("code"), QUrl::FullyDecoded);
    if (code.isEmpty()) {
        respond(socket, 400, QStringLiteral("Antwort ohne Code."));
        return;
    }
    respond(socket, 200, QStringLiteral("Anmeldung bei YouTube abgeschlossen. Dieses Fenster kann geschlossen werden."));
    exchangeCode(code);
}

void YouTubeAuth::exchangeCode(const QString &code)
{
    m_loginTimer->stop();
    stopLoopback();
    m_pending.reset();
    m_oauthState.clear();
    QList<std::pair<QString, QString>> fields{{QStringLiteral("code"), code}, {QStringLiteral("client_id"), m_clientId}};
    if (!m_clientSecret.isEmpty())
        fields.append({QStringLiteral("client_secret"), m_clientSecret});
    fields.append({QStringLiteral("redirect_uri"), m_redirectUri});
    fields.append({QStringLiteral("grant_type"), QStringLiteral("authorization_code")});
    fields.append({QStringLiteral("code_verifier"), m_codeVerifier});
    m_codeVerifier.clear();
    QNetworkReply *reply = postForm(QStringLiteral("/token"), fields);
    m_loginReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] { onExchangeReply(reply); });
    emit changed();
}

void YouTubeAuth::onExchangeReply(QNetworkReply *reply)
{
    reply->deleteLater();
    if (reply != m_loginReply)
        return; // abgebrochen
    m_loginReply = nullptr;
    m_redirectUri.clear();
    const int status = httpStatus(reply);
    const QJsonObject body = jsonBody(reply);
    const QString access = body.value(QStringLiteral("access_token")).toString();
    if (status != 200 || access.isEmpty()) {
        const QString cause = status == 0 ? reply->errorString()
                              : status != 200 ? QStringLiteral("%1, %2").arg(status).arg(errorText(body))
                                              : QStringLiteral("ohne Token");
        qWarning("YouTube: Anmeldung nicht abgeschlossen (%s)", qPrintable(cause));
        setState(stateWithoutLogin(State::Error), QStringLiteral("Anmeldung bei YouTube nicht abgeschlossen (%1).").arg(cause));
        return;
    }
    Token token;
    token.accessToken = access;
    token.refreshToken = body.value(QStringLiteral("refresh_token")).toString();
    token.expiresAt = QDateTime::currentDateTimeUtc().addSecs(body.value(QStringLiteral("expires_in")).toInt());
    token.scopes = body.value(QStringLiteral("scope")).toString().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    m_newToken = token;
    if (token.refreshToken.isEmpty()) {
        rejectNewToken(QStringLiteral("Google hat kein Refresh-Token geschickt. Neu anmelden."));
        return;
    }
    fetchChannel();
}

// Kanal des neuen Tokens (channels.list, mine=true, 1 Einheit Kontingent), dann ablegen.
void YouTubeAuth::fetchChannel()
{
    QUrl url = m_endpoints.apiUrl(QStringLiteral("/youtube/v3/channels"));
    url.setQuery(QStringLiteral("part=snippet&mine=true"));
    QNetworkRequest request(url);
    request.setRawHeader("Authorization", "Bearer " + m_newToken->accessToken.toUtf8());
    request.setTransferTimeout(m_timing.requestTimeout);
    QNetworkReply *reply = m_network->get(request);
    m_loginReply = reply;
    emit quotaUsed(quotacost::kChannelsList);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply != m_loginReply || !m_newToken)
            return;
        m_loginReply = nullptr;
        const int status = httpStatus(reply);
        const QJsonObject body = jsonBody(reply);
        if (status != 200) {
            rejectNewToken(QStringLiteral("YouTube-Kanal nicht abrufbar (%1). Neu anmelden.")
                               .arg(status == 0 ? reply->errorString()
                                                : QStringLiteral("%1, %2").arg(status).arg(errorText(body))));
            return;
        }
        const QJsonObject channel = body.value(QStringLiteral("items")).toArray().first().toObject();
        Token token = *m_newToken;
        token.channelId = channel.value(QStringLiteral("id")).toString();
        token.channelTitle = channel.value(QStringLiteral("snippet")).toObject().value(QStringLiteral("title")).toString();
        if (token.channelId.isEmpty()) {
            rejectNewToken(QStringLiteral("Dieses Google-Konto hat keinen YouTube-Kanal. Mit dem Konto des Kanals anmelden."));
            return;
        }
        m_newToken = token;
        const QPointer<YouTubeAuth> self(this);
        save(token, [self, token](bool ok) {
            if (!self || !self->m_newToken)
                return;
            self->m_newToken.reset();
            if (!ok) {
                self->setState(self->stateWithoutLogin(State::Error),
                               QStringLiteral("Anmeldung bei YouTube nicht gespeichert (systemd-creds, siehe "
                                              "Protokoll des Kerns)."));
                return;
            }
            ++self->m_generation; // Antworten zum alten Token zählen nicht mehr
            self->stopTimers();
            self->m_refreshing = false;
            self->finishRenewals(false);
            self->m_token = token;
            self->m_retryAttempt = 0;
            qInfo("YouTube: angemeldet als %s", qPrintable(token.channelTitle));
            self->setState(State::Ok, self->scopeMessage());
            self->scheduleTimers();
            emit self->changed();
        });
    });
}

void YouTubeAuth::rejectNewToken(const QString &message)
{
    // Das Token wird nicht gebraucht: bei Google zurückgeben, Antwort egal.
    const QString token = m_newToken->refreshToken.isEmpty() ? m_newToken->accessToken : m_newToken->refreshToken;
    QNetworkReply *revoke = postForm(QStringLiteral("/revoke"), {{QStringLiteral("token"), token}});
    connect(revoke, &QNetworkReply::finished, revoke, &QObject::deleteLater);
    m_newToken.reset();
    qWarning("YouTube: Anmeldung abgewiesen: %s", qPrintable(message));
    setState(stateWithoutLogin(State::Error), message);
    emit changed();
}

// --- Erneuern ------------------------------------------------------------------------------------

void YouTubeAuth::renew(std::function<void(bool)> done)
{
    if (m_state == State::Expired || m_token.refreshToken.isEmpty()) {
        done(false);
        return;
    }
    m_renewals.append(std::move(done));
    refresh();
}

void YouTubeAuth::refresh()
{
    if (m_refreshing)
        return;
    if (m_token.refreshToken.isEmpty()) {
        expire();
        return;
    }
    m_refreshing = true;
    m_refreshTimer->stop();
    QList<std::pair<QString, QString>> fields{{QStringLiteral("client_id"), m_clientId}};
    if (!m_clientSecret.isEmpty())
        fields.append({QStringLiteral("client_secret"), m_clientSecret});
    fields.append({QStringLiteral("grant_type"), QStringLiteral("refresh_token")});
    fields.append({QStringLiteral("refresh_token"), m_token.refreshToken});
    QNetworkReply *reply = postForm(QStringLiteral("/token"), fields);
    const quint64 generation = m_generation;
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation] {
        reply->deleteLater();
        if (generation != m_generation)
            return;
        onRefreshReply(reply);
    });
}

void YouTubeAuth::onRefreshReply(QNetworkReply *reply)
{
    m_refreshing = false;
    const int status = httpStatus(reply);
    const QJsonObject body = jsonBody(reply);
    if (status == 200 && !body.value(QStringLiteral("access_token")).toString().isEmpty()) {
        m_token.accessToken = body.value(QStringLiteral("access_token")).toString();
        // Google schickt meist kein neues Refresh-Token; dann bleibt das alte gültig.
        const QString refreshToken = body.value(QStringLiteral("refresh_token")).toString();
        if (!refreshToken.isEmpty())
            m_token.refreshToken = refreshToken;
        m_token.expiresAt = QDateTime::currentDateTimeUtc().addSecs(body.value(QStringLiteral("expires_in")).toInt());
        if (body.contains(QStringLiteral("scope")))
            m_token.scopes = body.value(QStringLiteral("scope")).toString().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        m_retryAttempt = 0;
        const QPointer<YouTubeAuth> self(this);
        save(m_token, [self](bool ok) {
            if (self && !ok)
                self->setState(self->m_state, QStringLiteral("Erneuerte Anmeldung bei YouTube nicht gespeichert. "
                                                             "Nach einem Neustart wird sie erneut erneuert."));
        });
        qInfo("YouTube: Anmeldung erneuert");
        setState(State::Ok, scopeMessage());
        scheduleTimers();
        emit changed();
        finishRenewals(true);
        return;
    }
    if (status == 400 || status == 401) {
        qWarning("YouTube: Erneuern abgewiesen (%d, %s)", status, qPrintable(errorText(body)));
        expire();
        return;
    }
    finishRenewals(false);
    networkProblem(reply, [this] { refresh(); });
}

void YouTubeAuth::expire()
{
    stopTimers();
    m_token.accessToken.clear();
    m_token.refreshToken.clear();
    qWarning("YouTube: Anmeldung abgelaufen");
    setState(State::Expired, QStringLiteral("Anmeldung bei YouTube abgelaufen. Im Dialog «Einstellungen» neu anmelden."));
    finishRenewals(false);
}

void YouTubeAuth::finishRenewals(bool ok)
{
    const QList<std::function<void(bool)>> renewals = std::exchange(m_renewals, {});
    for (const auto &done : renewals)
        done(ok);
}

// --- Abmelden ------------------------------------------------------------------------------------

void YouTubeAuth::logout()
{
    ++m_generation;
    stopLogin();
    stopTimers();
    m_refreshing = false;
    finishRenewals(false);
    const QString token = m_token.refreshToken.isEmpty() ? m_token.accessToken : m_token.refreshToken;
    if (!token.isEmpty()) {
        QNetworkReply *revoke = postForm(QStringLiteral("/revoke"), {{QStringLiteral("token"), token}});
        connect(revoke, &QNetworkReply::finished, revoke, &QObject::deleteLater);
    }
    m_token = Token();
    QString error;
    if (!m_store->remove(&error))
        qWarning("YouTube: %s", qPrintable(error));
    qInfo("YouTube: abgemeldet");
    setState(State::Off, error);
    emit changed();
}

void YouTubeAuth::unload()
{
    ++m_generation;
    stopLogin();
    stopTimers();
    m_refreshing = false;
    finishRenewals(false);
    m_token = Token();
    setState(State::Off, QString());
    emit changed();
}

// --- Ablage --------------------------------------------------------------------------------------

void YouTubeAuth::save(const Token &token, std::function<void(bool)> done)
{
    const QPointer<YouTubeAuth> self(this);
    m_store->write(QString::fromUtf8(tokenToJson(token)), [self, done](const QString &error) {
        if (!self)
            return;
        if (!error.isEmpty())
            qWarning("YouTube: %s", qPrintable(error));
        done(error.isEmpty());
    });
}

std::optional<YouTubeAuth::Token> YouTubeAuth::tokenFromJson(const QByteArray &json)
{
    const QJsonObject object = QJsonDocument::fromJson(json).object();
    Token token;
    token.accessToken = object.value(QStringLiteral("access_token")).toString();
    token.refreshToken = object.value(QStringLiteral("refresh_token")).toString();
    token.expiresAt = QDateTime::fromString(object.value(QStringLiteral("expires_at")).toString(), Qt::ISODateWithMs);
    token.channelId = object.value(QStringLiteral("channel_id")).toString();
    token.channelTitle = object.value(QStringLiteral("channel_title")).toString();
    for (const QJsonValue &scope : object.value(QStringLiteral("scopes")).toArray())
        token.scopes.append(scope.toString());
    if (token.accessToken.isEmpty() || token.refreshToken.isEmpty() || !token.expiresAt.isValid()
        || token.channelId.isEmpty())
        return std::nullopt;
    token.expiresAt = token.expiresAt.toUTC();
    return token;
}

QByteArray YouTubeAuth::tokenToJson(const Token &token)
{
    return QJsonDocument(QJsonObject{
                             {QStringLiteral("access_token"), token.accessToken},
                             {QStringLiteral("refresh_token"), token.refreshToken},
                             {QStringLiteral("expires_at"), token.expiresAt.toUTC().toString(Qt::ISODateWithMs)},
                             {QStringLiteral("channel_id"), token.channelId},
                             {QStringLiteral("channel_title"), token.channelTitle},
                             {QStringLiteral("scopes"), QJsonArray::fromStringList(token.scopes)},
                         })
        .toJson(QJsonDocument::Compact);
}

} // namespace dss::youtube
