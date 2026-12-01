#pragma once

#include "youtubeendpoints.h"

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <functional>
#include <optional>

class QNetworkAccessManager;
class QNetworkReply;
class QTcpServer;
class QTcpSocket;
class QTimer;

namespace dss {
class SecretStore;
}

// Anmeldung bei Google für YouTube (P16 A10, Plan 6), Muster wie dss::twitch::TwitchAuth.
//
// Ablauf (Entscheid A10): «OAuth 2.0 for Mobile & Desktop Apps» mit Loopback und PKCE statt
// Gerätecode. Ob youtube.readonly im Gerätecode-Ablauf erlaubt ist, ist laut Recherche widersprüchlich
// (die allgemeine Liste #allowedscopes nennt es nicht); Vorgabe von Lotse: gleich Loopback bauen.
// - Anmelden: Der Kern lauscht auf 127.0.0.1 mit einem freien Port (nur für diese Anmeldung, höchstens
//   Timing::loginTimeout) und bietet die Adresse für die Zustimmung an (Pending::authorizationUrl); das
//   Fenster öffnet sie im Browser (A12). Google leitet danach auf http://127.0.0.1:<Port>/?code=…&state=…
//   um. Stimmt state nicht, bleibt die Anfrage ohne Wirkung (Schutz gegen fremde Aufrufe). Dann Tausch
//   des Codes mit code_verifier (PKCE, S256), danach channels.list (mine=true) für Kanal-ID und
//   Kanalname; erst dann wird abgelegt.
// - Client Secret: Desktop-Clients von Google haben eines (gilt dort nicht als geheim); ist eines gesetzt,
//   geht es beim Tausch und beim Erneuern mit. Abgelegt wird es trotzdem verschlüsselt (Regel 12, A12).
// - Erneuern: 10 min vor Ablauf (frühestens nach der halben Lebensdauer) und auf Wunsch (401 der Data API, renew). Google schickt beim Erneuern
//   meist kein neues Refresh-Token; dann bleibt das alte. Abgewiesen (400 invalid_grant, 401): Zustand
//   Expired. Netzfehler: neuer Versuch nach 2 s, danach doppelt so lang bis 60 s, ±20 % Zufall.
// - Kein stündliches Prüfen wie bei Twitch (Google verlangt es nicht); beim Laden wird nur erneuert,
//   wenn das Token bald abläuft.
// - Abmelden: POST /revoke mit dem Refresh-Token (nimmt die ganze Freigabe zurück), Datei löschen.
// - Nie im Protokoll oder in Meldungen: Access- und Refresh-Token, Code, code_verifier, state, Secret.
//
// Quellen (A10 ohne Netz; Recherche build/vorlage-p16/recherche-apis.md, Thema 3, Werte dort als
// [Wissen] markiert, vor der ersten echten Anmeldung an der Quelle prüfen):
//   https://developers.google.com/identity/protocols/oauth2/native-app (Loopback-Adresse 127.0.0.1 mit
//     Port, code_challenge, code_challenge_method S256, state, Tausch mit code_verifier, Erneuern,
//     Widerrufen)
//   https://datatracker.ietf.org/doc/html/rfc7636 (PKCE: code_verifier 43 bis 128 Zeichen aus
//     [A-Z a-z 0-9 - . _ ~], code_challenge = BASE64URL(SHA256(code_verifier)) ohne «=»)
//   https://datatracker.ietf.org/doc/html/rfc8252#section-7.3 (Loopback-Umleitung für native Apps)
//   https://developers.google.com/identity/protocols/oauth2/limited-input-device#allowedscopes (Gerätecode)
//   https://developers.google.com/youtube/v3/docs/channels/list (mine=true, part=snippet)
//   https://developers.google.com/identity/protocols/oauth2 (Refresh-Token verfällt nach 7 Tagen, solange
//     das Projekt im Status «Testing» ist)

namespace dss::youtube {

// Recht für das Lesen des Live-Chats (Plan 6).
QString readonlyScope();

class YouTubeAuth : public QObject
{
    Q_OBJECT

public:
    // Off: nicht angemeldet. Checking: Token gelesen, Erneuern läuft. Ok: angemeldet (fehlendes Recht
    // steht in message). Expired: Anmeldung abgelaufen, wartet auf den Nutzer. Error: Fehler (Netz,
    // Datei, abgewiesene Anmeldung); bei Netzfehlern läuft ein neuer Versuch.
    enum class State { Off, Checking, Ok, Expired, Error };

    // Zeiten in ms; die Tests kürzen sie.
    struct Timing
    {
        int refreshMargin = 10 * 60 * 1000;
        int retryMin = 2000;
        int retryMax = 60000;
        int requestTimeout = 15000;
        int loginTimeout = 5 * 60 * 1000; // so lange lauscht der Kern auf 127.0.0.1
    };

    struct Pending
    {
        QUrl authorizationUrl; // zum Öffnen im Browser; enthält state, nie ins Protokoll
        QDateTime expiresAt;   // UTC
    };

    // store gehört dem Aufrufer und lebt länger als diese Instanz.
    YouTubeAuth(QNetworkAccessManager *network, SecretStore *store, QObject *parent = nullptr);
    YouTubeAuth(QNetworkAccessManager *network, SecretStore *store, const Timing &timing, QObject *parent = nullptr);
    ~YouTubeAuth() override;

    void setEndpoints(const Endpoints &endpoints) { m_endpoints = endpoints; }
    void setClientId(const QString &clientId) { m_clientId = clientId; }
    // Leer: kein Secret.
    void setClientSecret(const QString &secret) { m_clientSecret = secret; }

    // Gespeichertes Token lesen (Start des Kerns).
    void load();
    void startLogin();
    void cancelLogin();
    void logout();
    // YouTube aus oder neue Client-ID: alles anhalten und das Token aus dem Speicher nehmen, die Datei
    // bleibt (Zustand Off). load() liest sie wieder.
    void unload();
    void markExpired() { expire(); }

    State state() const { return m_state; }
    // Beschreibung auf Deutsch; leer, wenn alles in Ordnung ist.
    QString message() const { return m_message; }
    std::optional<Pending> pending() const { return m_pending; }
    QString channelId() const { return m_token.channelId; }
    QString channelTitle() const { return m_token.channelTitle; }
    QStringList scopes() const { return m_token.scopes; }
    QDateTime expiresAt() const { return m_token.expiresAt; }

    // Bearer-Token für die Data API (A11); leer, wenn abgelaufen oder nicht angemeldet.
    QString accessToken() const;
    // Neues Token holen (nach 401); done(true), wenn es danach ein gültiges gibt.
    void renew(std::function<void(bool)> done);

signals:
    // Zustand, Meldung, Kanal oder laufende Anmeldung haben sich geändert.
    void changed();
    // P16 A11: Ein Aufruf der Data API ist unterwegs (channels.list bei der Anmeldung); units für
    // YouTubeQuota::charge.
    void quotaUsed(int units);

private:
    struct Token
    {
        QString accessToken;
        QString refreshToken;
        QDateTime expiresAt;
        QString channelId;
        QString channelTitle;
        QStringList scopes;
    };

    QString scopeMessage() const;
    void setState(State state, const QString &message);
    State stateWithoutLogin(State fallback) const;
    QNetworkReply *postForm(const QString &path, const QList<std::pair<QString, QString>> &fields);
    void stopTimers();
    void scheduleTimers();
    void scheduleRetry(std::function<void()> action);
    void networkProblem(QNetworkReply *reply, std::function<void()> retry);

    void stopLogin();
    void stopLoopback();
    void onLoopbackConnection();
    void onLoopbackData(QTcpSocket *socket);
    void loginExpired();
    void exchangeCode(const QString &code);
    void onExchangeReply(QNetworkReply *reply);
    void fetchChannel();
    void rejectNewToken(const QString &message);

    void refresh();
    void onRefreshReply(QNetworkReply *reply);
    void expire();
    void finishRenewals(bool ok);

    void save(const Token &token, std::function<void(bool)> done);
    static std::optional<Token> tokenFromJson(const QByteArray &json);
    static QByteArray tokenToJson(const Token &token);

    QNetworkAccessManager *m_network;
    SecretStore *m_store;
    Timing m_timing;
    Endpoints m_endpoints = Endpoints::google();
    QString m_clientId;
    QString m_clientSecret;

    State m_state = State::Off;
    QString m_message;
    Token m_token;

    // Anmeldung über Loopback
    std::optional<Pending> m_pending;
    QTcpServer *m_loopback = nullptr;
    QHash<QTcpSocket *, QByteArray> m_loopbackBuffers;
    QString m_redirectUri;
    QString m_codeVerifier;
    QString m_oauthState;
    QTimer *m_loginTimer;
    QPointer<QNetworkReply> m_loginReply;
    // Neues Token aus der Anmeldung, bis Kanal und Ablage durch sind.
    std::optional<Token> m_newToken;

    QTimer *m_refreshTimer;
    QTimer *m_retryTimer;
    std::function<void()> m_retryAction;
    int m_retryAttempt = 0;
    bool m_refreshing = false;
    QList<std::function<void(bool)>> m_renewals;
    // Zählt Aufträge; eine Antwort zu einem älteren Auftrag (vor logout oder neuer Anmeldung) zählt
    // nicht mehr.
    quint64 m_generation = 0;
};

} // namespace dss::youtube
