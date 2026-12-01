#pragma once

// Testserver für die Anbindung an YouTube (P16 A10, Plan 6): ein kleiner HTTP-Teil auf QTcpServer für
// die Zustimmung (/o/oauth2/v2/auth), die Token (/token, /revoke) und die Data API (/youtube/v3/…), alles
// auf demselben Port von 127.0.0.1, ohne Netz, ohne Konto, ohne TLS. Vom Test gesteuert, Muster wie
// tests/twitchtestserver.h. A11 ergänzt Broadcasts und Live-Chat.
//
// Verhalten nach der Doku von Google (Quellen in src/youtube/youtubeauth.h, dort als [Wissen] markiert):
// - GET /o/oauth2/v2/auth (der «Browser» des Tests): merkt sich client_id, redirect_uri, scope,
//   code_challenge, state und leitet mit 302 auf redirect_uri/?code=…&state=… um (decision Approve)
//   oder mit error=access_denied (Deny). Falsche client_id: 400 ohne Umleitung.
// - POST /token, grant_type authorization_code: Code nur einmal, redirect_uri gleich wie bei der
//   Zustimmung, BASE64URL(SHA256(code_verifier)) gleich code_challenge, client_id und (wenn gesetzt)
//   client_secret; sonst 400 {"error": "invalid_grant"} bzw. 401 {"error": "invalid_client"}.
//   grant_type refresh_token: neues Access-Token, Refresh-Token bleibt (rotateRefresh: neues);
//   widerrufen oder rejectRefresh: 400 invalid_grant. failToken: so viele Anfragen mit 500.
// - POST /revoke: token (Access oder Refresh) nimmt die ganze Freigabe zurück.
// - GET /youtube/v3/channels?part=snippet&mine=true mit «Authorization: Bearer …»: der Kanal des
//   Tokens; ohne Kanal items leer; ungültig 401 mit {"error": {"code": 401, "message": …}}.
//
// A11 (Quellen in src/youtube/youtubelivechat.h, teils [Wissen]):
// - GET /youtube/v3/liveBroadcasts?part=snippet&broadcastStatus=active: die Sendungen in
//   activeBroadcasts mit snippet.liveChatId. mine zusammen mit broadcastStatus: 400
//   incompatibleParameters (laut Doku ist nur einer der Filter erlaubt).
// - GET /youtube/v3/liveChat/messages?liveChatId=…&part=snippet,authorDetails[&pageToken=…]: die
//   Nachrichten aus chats[liveChatId] ab der Stelle im pageToken («seite-N»), nextPageToken,
//   pollingIntervalMillis; offlineAt bei offlineChats. Unbekannte liveChatId: 404 liveChatNotFound;
//   endedChats: 403 liveChatEnded.
// - quotaExceeded: jede Anfrage an die Data API 403 quotaExceeded; failApi: so viele mit 500.
//   Fehler der Data API mit errors[0].reason wie bei Google.
//
// Tokens sind zufällig mit fester Vorsilbe (yt-zugang-, yt-erneuerung-, yt-code-), damit Tests sie im
// Protokoll suchen können.

#include <QCryptographicHash>
#include <QDateTime>
#include <QHash>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

#include <optional>

namespace testhelp {

struct YouTubeHttpRequest
{
    QByteArray method;
    QString path;
    QUrlQuery query;
    QHash<QByteArray, QByteArray> headers; // Namen in Kleinbuchstaben
    QByteArray body;
    qint64 receivedMs = 0; // Empfang (ms seit 1970), für Abstände (A11)

    QString formValue(const QString &name) const
    {
        return QUrlQuery(QString::fromUtf8(body).replace(QLatin1Char('+'), QLatin1Char(' ')))
            .queryItemValue(name, QUrl::FullyDecoded);
    }
    QString queryValue(const QString &name) const { return query.queryItemValue(name, QUrl::FullyDecoded); }
};

// Ein Google-Konto; ohne channelId hat es keinen YouTube-Kanal.
struct YouTubeTestAccount
{
    QString channelId;
    QString channelTitle;
};

class YouTubeTestServer : public QObject
{
public:
    enum class Decision { Approve, Deny };

    struct Authorization
    {
        QString clientId;
        QString redirectUri;
        QString scope;
        QString challenge;
        QString challengeMethod;
        QString state;
        QString accessType;
        QString code; // leer bei Deny
        YouTubeTestAccount account;
        bool used = false;
    };
    struct Token
    {
        QString access;
        QString refresh;
        YouTubeTestAccount account;
        QString scope;
        bool accessValid = true;
        bool revoked = false;
    };

    explicit YouTubeTestServer(QObject *parent = nullptr)
        : QObject(parent)
    {
    }
    ~YouTubeTestServer() override { stop(); }

    bool start()
    {
        stop();
        m_server = new QTcpServer(this);
        connect(m_server, &QTcpServer::newConnection, this, &YouTubeTestServer::onNewConnection);
        if (!m_server->listen(QHostAddress::LocalHost, m_port))
            return false;
        m_port = m_server->serverPort();
        return true;
    }
    void stop()
    {
        if (m_server) {
            m_server->close();
            m_server->deleteLater();
            m_server = nullptr;
        }
        const QList<QPointer<QTcpSocket>> clients = m_clients;
        m_clients.clear();
        for (const QPointer<QTcpSocket> &c : clients) {
            if (c)
                c->abort();
        }
    }

    quint16 port() const { return m_port; }
    QUrl baseUrl() const { return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(m_port)); }

    // --- Steuerung durch den Test
    QString clientId = QStringLiteral("testclient.apps.googleusercontent.com");
    QString clientSecret; // leer: keines verlangt
    int accessExpiresIn = 3599;
    Decision decision = Decision::Approve;
    YouTubeTestAccount account{QStringLiteral("UCtestkanal000000000001"), QStringLiteral("Testkanal")};
    QString grantedScope = QStringLiteral("https://www.googleapis.com/auth/youtube.readonly");
    bool sendRefreshToken = true; // Antwort auf den Tausch mit refresh_token
    bool rotateRefresh = false;   // Erneuern mit neuem Refresh-Token
    bool rejectRefresh = false;
    bool rejectCode = false;      // nächster Tausch: 400 invalid_grant
    int failToken = 0;            // so viele Anfragen an /token mit 500

    QList<Authorization> authorizations;
    QList<Token> tokens;
    QList<YouTubeHttpRequest> log;
    int pkceChecked = 0; // Tausch mit passendem code_verifier

    // A11: Sendungen und Live-Chat
    struct Broadcast
    {
        QString id;
        QString title;
        QString liveChatId;
    };
    QList<Broadcast> activeBroadcasts;
    QHash<QString, QJsonArray> chats; // liveChatId → alle Nachrichten in der Reihenfolge
    QSet<QString> endedChats;         // 403 liveChatEnded
    QSet<QString> offlineChats;       // Antwort mit offlineAt
    int pollingIntervalMillis = 200;
    bool quotaExceeded = false;
    int failApi = 0;

    void addMessage(const QString &liveChatId, const QJsonObject &item) { chats[liveChatId].append(item); }

    static QString timestamp(const QDateTime &time)
    {
        return time.toUTC().toString(Qt::ISODateWithMs);
    }
    static QJsonObject author(const QString &channelId, const QString &name, bool owner = false, bool moderator = false,
                              bool member = false, bool verified = false)
    {
        return {{QStringLiteral("channelId"), channelId},
                {QStringLiteral("channelUrl"), QStringLiteral("http://www.youtube.com/channel/") + channelId},
                {QStringLiteral("displayName"), name},
                {QStringLiteral("profileImageUrl"), QStringLiteral("https://yt3.ggpht.com/test")},
                {QStringLiteral("isVerified"), verified},
                {QStringLiteral("isChatOwner"), owner},
                {QStringLiteral("isChatSponsor"), member},
                {QStringLiteral("isChatModerator"), moderator}};
    }
    static QJsonObject item(const QString &id, const QString &type, const QDateTime &published, const QJsonObject &authorDetails,
                            const QString &detailsName = {}, const QJsonObject &details = {}, const QString &display = {})
    {
        QJsonObject snippet{{QStringLiteral("type"), type},
                            {QStringLiteral("liveChatId"), QStringLiteral("chat")},
                            {QStringLiteral("authorChannelId"), authorDetails.value(QStringLiteral("channelId"))},
                            {QStringLiteral("publishedAt"), timestamp(published)},
                            {QStringLiteral("hasDisplayContent"), !display.isEmpty()},
                            {QStringLiteral("displayMessage"), display}};
        if (!detailsName.isEmpty())
            snippet.insert(detailsName, details);
        return {{QStringLiteral("kind"), QStringLiteral("youtube#liveChatMessage")},
                {QStringLiteral("etag"), QStringLiteral("etag-") + id},
                {QStringLiteral("id"), id},
                {QStringLiteral("snippet"), snippet},
                {QStringLiteral("authorDetails"), authorDetails}};
    }
    static QJsonObject textItem(const QString &id, const QJsonObject &authorDetails, const QString &text,
                                const QDateTime &published = QDateTime::currentDateTimeUtc())
    {
        return item(id, QStringLiteral("textMessageEvent"), published, authorDetails, QStringLiteral("textMessageDetails"),
                    {{QStringLiteral("messageText"), text}}, text);
    }
    static QJsonObject superChatItem(const QString &id, const QJsonObject &authorDetails, const QString &comment,
                                     const QString &amount, const QDateTime &published = QDateTime::currentDateTimeUtc())
    {
        QJsonObject details{{QStringLiteral("amountMicros"), QStringLiteral("5000000")},
                            {QStringLiteral("currency"), QStringLiteral("CHF")},
                            {QStringLiteral("amountDisplayString"), amount},
                            {QStringLiteral("tier"), 2}};
        if (!comment.isEmpty())
            details.insert(QStringLiteral("userComment"), comment);
        return item(id, QStringLiteral("superChatEvent"), published, authorDetails, QStringLiteral("superChatDetails"),
                    details, amount + QStringLiteral(" ") + comment);
    }
    static QJsonObject deletedItem(const QString &id, const QJsonObject &moderator, const QString &deletedId,
                                   const QDateTime &published = QDateTime::currentDateTimeUtc())
    {
        return item(id, QStringLiteral("messageDeletedEvent"), published, moderator, QStringLiteral("messageDeletedDetails"),
                    {{QStringLiteral("deletedMessageId"), deletedId}});
    }
    // durationSeconds leer: permanent; Google schreibt die Zahl als Text.
    static QJsonObject bannedItem(const QString &id, const QJsonObject &moderator, const QJsonObject &banned,
                                  const QString &durationSeconds = {},
                                  const QDateTime &published = QDateTime::currentDateTimeUtc())
    {
        QJsonObject details{{QStringLiteral("bannedUserDetails"), banned},
                            {QStringLiteral("banType"), durationSeconds.isEmpty() ? QStringLiteral("permanent")
                                                                                   : QStringLiteral("temporary")}};
        if (!durationSeconds.isEmpty())
            details.insert(QStringLiteral("banDurationSeconds"), durationSeconds);
        return item(id, QStringLiteral("userBannedEvent"), published, moderator, QStringLiteral("userBannedDetails"), details);
    }
    static QJsonObject endedItem(const QString &id, const QJsonObject &owner,
                                 const QDateTime &published = QDateTime::currentDateTimeUtc())
    {
        return item(id, QStringLiteral("chatEndedEvent"), published, owner);
    }

    int count(const QString &path, const QString &grantType = {}) const
    {
        int n = 0;
        for (const YouTubeHttpRequest &r : log) {
            if (r.path == path && (grantType.isEmpty() || r.formValue(QStringLiteral("grant_type")) == grantType))
                ++n;
        }
        return n;
    }
    QList<YouTubeHttpRequest> requestsTo(const QString &path) const
    {
        QList<YouTubeHttpRequest> result;
        for (const YouTubeHttpRequest &r : log) {
            if (r.path == path)
                result.append(r);
        }
        return result;
    }
    const Token *latestToken() const { return tokens.isEmpty() ? nullptr : &tokens.last(); }
    void invalidateAccess()
    {
        for (Token &t : tokens)
            t.accessValid = false;
    }
    // Alle Geheimnisse, die der Server ausgegeben oder gesehen hat (Suche im Protokoll).
    QStringList secrets() const
    {
        QStringList result;
        for (const Authorization &a : authorizations) {
            result << a.state;
            if (!a.code.isEmpty())
                result << a.code;
        }
        for (const Token &t : tokens)
            result << t.access << t.refresh;
        for (const YouTubeHttpRequest &r : log) {
            const QString verifier = r.formValue(QStringLiteral("code_verifier"));
            if (!verifier.isEmpty())
                result << verifier;
        }
        if (!clientSecret.isEmpty())
            result << clientSecret;
        return result;
    }

private:
    static QString random(const char *prefix)
    {
        return QLatin1String(prefix) + QUuid::createUuid().toString(QUuid::Id128).left(24);
    }

    void onNewConnection()
    {
        while (QTcpSocket *socket = m_server->nextPendingConnection()) {
            m_clients.append(socket);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { onData(socket); });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        }
    }

    void onData(QTcpSocket *socket)
    {
        QByteArray &buffer = m_buffers[socket];
        buffer += socket->readAll();
        const qsizetype headerEnd = buffer.indexOf("\r\n\r\n");
        if (headerEnd < 0)
            return;
        const QList<QByteArray> lines = buffer.left(headerEnd).split('\n');
        YouTubeHttpRequest request;
        const QList<QByteArray> first = lines.first().trimmed().split(' ');
        if (first.size() < 2) {
            socket->abort();
            return;
        }
        request.method = first.at(0);
        const QUrl target(QString::fromUtf8(first.at(1)));
        request.path = target.path();
        request.query = QUrlQuery(target.query());
        for (qsizetype i = 1; i < lines.size(); ++i) {
            const QByteArray line = lines.at(i).trimmed();
            const qsizetype colon = line.indexOf(':');
            if (colon > 0)
                request.headers.insert(line.left(colon).trimmed().toLower(), line.mid(colon + 1).trimmed());
        }
        const qsizetype length = request.headers.value("content-length").toLongLong();
        if (buffer.size() < headerEnd + 4 + length)
            return;
        request.body = buffer.mid(headerEnd + 4, length);
        request.receivedMs = QDateTime::currentMSecsSinceEpoch();
        m_buffers.remove(socket);
        log.append(request);
        handle(socket, request);
    }

    void reply(QTcpSocket *socket, int status, const QJsonObject &body, const QList<QByteArray> &extraHeaders = {})
    {
        const QByteArray content = QJsonDocument(body).toJson(QJsonDocument::Compact);
        QByteArray response = "HTTP/1.1 " + QByteArray::number(status) + " Test\r\n"
                              "Content-Type: application/json\r\n"
                              "Content-Length: " + QByteArray::number(content.size()) + "\r\n"
                              "Connection: close\r\n";
        for (const QByteArray &header : extraHeaders)
            response += header + "\r\n";
        response += "\r\n" + content;
        socket->write(response);
        socket->disconnectFromHost();
    }
    void oauthError(QTcpSocket *socket, int status, const QString &error)
    {
        reply(socket, status, {{QStringLiteral("error"), error}, {QStringLiteral("error_description"), error}});
    }
    void apiError(QTcpSocket *socket, int status, const QString &message, const QString &reason = {})
    {
        QJsonObject error{{QStringLiteral("code"), status}, {QStringLiteral("message"), message}};
        if (!reason.isEmpty())
            error.insert(QStringLiteral("errors"), QJsonArray{QJsonObject{{QStringLiteral("reason"), reason},
                                                                          {QStringLiteral("domain"), QStringLiteral("youtube.test")},
                                                                          {QStringLiteral("message"), message}}});
        reply(socket, status, {{QStringLiteral("error"), error}});
    }
    // Gültiges Token aus «Authorization: Bearer …», sonst nullptr.
    const Token *bearer(const YouTubeHttpRequest &request) const
    {
        const QByteArray auth = request.headers.value("authorization");
        const Token *token = nullptr;
        for (const Token &t : tokens) {
            if (auth == "Bearer " + t.access.toUtf8())
                token = &t;
        }
        if (!token || !token->accessValid || token->revoked)
            return nullptr;
        return token;
    }
    // Gemeinsame Prüfung der Data API (A11); false, wenn schon geantwortet ist.
    bool apiAllowed(QTcpSocket *socket, const YouTubeHttpRequest &request)
    {
        if (!bearer(request)) {
            apiError(socket, 401, QStringLiteral("Request had invalid authentication credentials."));
            return false;
        }
        if (quotaExceeded) {
            apiError(socket, 403, QStringLiteral("The request cannot be completed because you have exceeded your quota."),
                     QStringLiteral("quotaExceeded"));
            return false;
        }
        if (failApi > 0) {
            --failApi;
            apiError(socket, 500, QStringLiteral("Backend Error"), QStringLiteral("backendError"));
            return false;
        }
        return true;
    }

    void handleBroadcasts(QTcpSocket *socket, const YouTubeHttpRequest &request)
    {
        if (!apiAllowed(socket, request))
            return;
        if (request.query.hasQueryItem(QStringLiteral("mine")) && request.query.hasQueryItem(QStringLiteral("broadcastStatus"))) {
            apiError(socket, 400, QStringLiteral("Incompatible parameters specified in the request: mine, broadcastStatus"),
                     QStringLiteral("incompatibleParameters"));
            return;
        }
        if (request.queryValue(QStringLiteral("broadcastStatus")) != QLatin1String("active")
            || !request.queryValue(QStringLiteral("part")).split(QLatin1Char(',')).contains(QStringLiteral("snippet"))) {
            apiError(socket, 400, QStringLiteral("bad filter"), QStringLiteral("invalidValue"));
            return;
        }
        QJsonArray items;
        for (const Broadcast &b : activeBroadcasts)
            items.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("youtube#liveBroadcast")},
                                     {QStringLiteral("id"), b.id},
                                     {QStringLiteral("snippet"), QJsonObject{{QStringLiteral("title"), b.title},
                                                                             {QStringLiteral("liveChatId"), b.liveChatId}}}});
        reply(socket, 200, {{QStringLiteral("kind"), QStringLiteral("youtube#liveBroadcastListResponse")},
                            {QStringLiteral("items"), items}});
    }

    void handleMessages(QTcpSocket *socket, const YouTubeHttpRequest &request)
    {
        if (!apiAllowed(socket, request))
            return;
        const QString chatId = request.queryValue(QStringLiteral("liveChatId"));
        if (endedChats.contains(chatId)) {
            apiError(socket, 403, QStringLiteral("The live chat is no longer live."), QStringLiteral("liveChatEnded"));
            return;
        }
        if (!chats.contains(chatId)) {
            apiError(socket, 404, QStringLiteral("The live chat that you are trying to retrieve cannot be found."),
                     QStringLiteral("liveChatNotFound"));
            return;
        }
        if (request.queryValue(QStringLiteral("part")) != QLatin1String("snippet,authorDetails")) {
            apiError(socket, 400, QStringLiteral("bad part"), QStringLiteral("invalidValue"));
            return;
        }
        const QJsonArray all = chats.value(chatId);
        qsizetype start = 0;
        const QString page = request.queryValue(QStringLiteral("pageToken"));
        if (!page.isEmpty()) {
            bool ok = false;
            start = page.mid(6).toLongLong(&ok);
            if (!page.startsWith(QLatin1String("seite-")) || !ok || start > all.size()) {
                apiError(socket, 400, QStringLiteral("bad page token"), QStringLiteral("pageTokenInvalid"));
                return;
            }
        }
        QJsonArray items;
        for (qsizetype i = start; i < all.size(); ++i)
            items.append(all.at(i));
        QJsonObject body{{QStringLiteral("kind"), QStringLiteral("youtube#liveChatMessageListResponse")},
                         {QStringLiteral("pollingIntervalMillis"), pollingIntervalMillis},
                         {QStringLiteral("nextPageToken"), QStringLiteral("seite-%1").arg(all.size())},
                         {QStringLiteral("pageInfo"), QJsonObject{{QStringLiteral("totalResults"), items.size()},
                                                                  {QStringLiteral("resultsPerPage"), items.size()}}},
                         {QStringLiteral("items"), items}};
        if (offlineChats.contains(chatId))
            body.insert(QStringLiteral("offlineAt"), timestamp(QDateTime::currentDateTimeUtc()));
        reply(socket, 200, body);
    }

    void handle(QTcpSocket *socket, const YouTubeHttpRequest &request)
    {
        if (request.path == QLatin1String("/o/oauth2/v2/auth"))
            handleConsent(socket, request);
        else if (request.path == QLatin1String("/token"))
            handleToken(socket, request);
        else if (request.path == QLatin1String("/revoke"))
            handleRevoke(socket, request);
        else if (request.path == QLatin1String("/youtube/v3/channels"))
            handleChannels(socket, request);
        else if (request.path == QLatin1String("/youtube/v3/liveBroadcasts"))
            handleBroadcasts(socket, request);
        else if (request.path == QLatin1String("/youtube/v3/liveChat/messages"))
            handleMessages(socket, request);
        else
            apiError(socket, 404, QStringLiteral("not found"));
    }

    void handleConsent(QTcpSocket *socket, const YouTubeHttpRequest &request)
    {
        Authorization a;
        a.clientId = request.queryValue(QStringLiteral("client_id"));
        a.redirectUri = request.queryValue(QStringLiteral("redirect_uri"));
        a.scope = request.queryValue(QStringLiteral("scope"));
        a.challenge = request.queryValue(QStringLiteral("code_challenge"));
        a.challengeMethod = request.queryValue(QStringLiteral("code_challenge_method"));
        a.state = request.queryValue(QStringLiteral("state"));
        a.accessType = request.queryValue(QStringLiteral("access_type"));
        a.account = account;
        if (a.clientId != clientId || request.queryValue(QStringLiteral("response_type")) != QLatin1String("code")) {
            authorizations.append(a);
            oauthError(socket, 400, QStringLiteral("invalid_request"));
            return;
        }
        QUrlQuery back;
        if (decision == Decision::Approve) {
            a.code = random("yt-code-");
            back.addQueryItem(QStringLiteral("code"), QString::fromLatin1(QUrl::toPercentEncoding(a.code)));
        } else {
            back.addQueryItem(QStringLiteral("error"), QStringLiteral("access_denied"));
        }
        back.addQueryItem(QStringLiteral("state"), QString::fromLatin1(QUrl::toPercentEncoding(a.state)));
        authorizations.append(a);
        QUrl location(a.redirectUri);
        location.setPath(QStringLiteral("/"));
        location.setQuery(back);
        reply(socket, 302, {}, {"Location: " + location.toEncoded()});
    }

    void handleToken(QTcpSocket *socket, const YouTubeHttpRequest &request)
    {
        if (failToken > 0) {
            --failToken;
            oauthError(socket, 500, QStringLiteral("internal_failure"));
            return;
        }
        if (request.formValue(QStringLiteral("client_id")) != clientId
            || (!clientSecret.isEmpty() && request.formValue(QStringLiteral("client_secret")) != clientSecret)) {
            oauthError(socket, 401, QStringLiteral("invalid_client"));
            return;
        }
        const QString grant = request.formValue(QStringLiteral("grant_type"));
        if (grant == QLatin1String("authorization_code")) {
            const QString code = request.formValue(QStringLiteral("code"));
            for (Authorization &a : authorizations) {
                if (a.code.isEmpty() || a.code != code)
                    continue;
                if (a.used || rejectCode || a.redirectUri != request.formValue(QStringLiteral("redirect_uri")))
                    break;
                const QByteArray challenge = QCryptographicHash::hash(
                    request.formValue(QStringLiteral("code_verifier")).toLatin1(), QCryptographicHash::Sha256)
                    .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
                if (a.challengeMethod != QLatin1String("S256") || QString::fromLatin1(challenge) != a.challenge)
                    break;
                ++pkceChecked;
                a.used = true;
                Token token{random("yt-zugang-"), random("yt-erneuerung-"), a.account, grantedScope};
                tokens.append(token);
                QJsonObject body{{QStringLiteral("access_token"), token.access},
                                 {QStringLiteral("expires_in"), accessExpiresIn},
                                 {QStringLiteral("scope"), token.scope},
                                 {QStringLiteral("token_type"), QStringLiteral("Bearer")}};
                if (sendRefreshToken)
                    body.insert(QStringLiteral("refresh_token"), token.refresh);
                reply(socket, 200, body);
                return;
            }
            rejectCode = false;
            oauthError(socket, 400, QStringLiteral("invalid_grant"));
            return;
        }
        if (grant == QLatin1String("refresh_token")) {
            const QString value = request.formValue(QStringLiteral("refresh_token"));
            for (qsizetype i = 0; i < tokens.size(); ++i) {
                if (tokens[i].refresh != value)
                    continue;
                if (tokens[i].revoked || rejectRefresh)
                    break;
                Token token{random("yt-zugang-"), tokens[i].refresh, tokens[i].account, tokens[i].scope};
                if (rotateRefresh) {
                    tokens[i].revoked = true;
                    token.refresh = random("yt-erneuerung-");
                }
                tokens.append(token);
                QJsonObject body{{QStringLiteral("access_token"), token.access},
                                 {QStringLiteral("expires_in"), accessExpiresIn},
                                 {QStringLiteral("scope"), token.scope},
                                 {QStringLiteral("token_type"), QStringLiteral("Bearer")}};
                if (rotateRefresh)
                    body.insert(QStringLiteral("refresh_token"), token.refresh);
                reply(socket, 200, body);
                return;
            }
            oauthError(socket, 400, QStringLiteral("invalid_grant"));
            return;
        }
        oauthError(socket, 400, QStringLiteral("unsupported_grant_type"));
    }

    void handleRevoke(QTcpSocket *socket, const YouTubeHttpRequest &request)
    {
        const QString value = request.formValue(QStringLiteral("token"));
        bool found = false;
        for (Token &t : tokens) {
            if (t.access == value || t.refresh == value) {
                // Die ganze Freigabe: alle Tokens mit demselben Refresh-Token
                const QString refresh = t.refresh;
                for (Token &u : tokens) {
                    if (u.refresh == refresh)
                        u.revoked = true;
                }
                found = true;
                break;
            }
        }
        if (!found) {
            oauthError(socket, 400, QStringLiteral("invalid_token"));
            return;
        }
        reply(socket, 200, {});
    }

    void handleChannels(QTcpSocket *socket, const YouTubeHttpRequest &request)
    {
        const QByteArray auth = request.headers.value("authorization");
        const Token *token = nullptr;
        for (const Token &t : tokens) {
            if (auth == "Bearer " + t.access.toUtf8())
                token = &t;
        }
        if (!token || !token->accessValid || token->revoked) {
            apiError(socket, 401, QStringLiteral("Request had invalid authentication credentials."));
            return;
        }
        if (request.queryValue(QStringLiteral("mine")) != QLatin1String("true")) {
            apiError(socket, 400, QStringLiteral("missing filter"));
            return;
        }
        QJsonArray items;
        if (!token->account.channelId.isEmpty())
            items.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("youtube#channel")},
                                     {QStringLiteral("id"), token->account.channelId},
                                     {QStringLiteral("snippet"), QJsonObject{{QStringLiteral("title"), token->account.channelTitle}}}});
        reply(socket, 200, {{QStringLiteral("kind"), QStringLiteral("youtube#channelListResponse")},
                            {QStringLiteral("pageInfo"), QJsonObject{{QStringLiteral("totalResults"), items.size()},
                                                                     {QStringLiteral("resultsPerPage"), 5}}},
                            {QStringLiteral("items"), items}});
    }

    QPointer<QTcpServer> m_server;
    QList<QPointer<QTcpSocket>> m_clients;
    QHash<QTcpSocket *, QByteArray> m_buffers;
    quint16 m_port = 0;
};

} // namespace testhelp
