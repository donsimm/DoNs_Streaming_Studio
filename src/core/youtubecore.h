#pragma once

#include "youtubeendpoints.h"
#include "youtubequota.h"

#include <QObject>
#include <QString>

#include <functional>
#include <memory>

class QNetworkAccessManager;
class QTimer;

namespace dss {
class SecretStore;
}
namespace dss::events {
class EventBus;
}
namespace dss::youtube {
class YouTubeAuth;
class YouTubeLiveChat;
}

// P16 A12: Anbindung an YouTube im Kern (Plan P16, 6.), nur mit DSS_CORE_YOUTUBE. Hält Anmeldung,
// Kontingent und Live-Chat zusammen, Muster wie dss::twitch::TwitchService. Kennt protocol.h nicht;
// CoreService übersetzt Zustand und Anfragen in die Schnittstelle (youtube_status, youtube_login_*,
// connections.youtube), Funktionen in youtubecore.cpp.
//
// - Ein- und ausschalten mit configure(enabled, clientId, dailyLimit) aus kern.ini [youtube]. Aus
//   oder ohne Client-ID: alles angehalten (Live-Chat stop(), Anmeldung unload()), die Datei bleibt.
// - Ablage (Regel 12): youtube-token.cred und youtube-client-secret.cred neben kern.ini, über
//   dss::SecretStore (systemd-creds, Namen dss-youtube-token, dss-youtube-client-secret).
// - Kontingent: channels.list der Anmeldung (YouTubeAuth::quotaUsed) zählt mit. Entscheid A12: Der
//   Verbrauch des Tages liegt in youtube-kontingent.json im Datenordner (Tag nach Pazifikzeit,
//   Einheiten, quotaExceeded), damit ein Neustart am selben Tag nicht wieder bei 0 beginnt; geschrieben
//   bei jeder Änderung des Zustands, sonst höchstens alle kQuotaSaveMs und beim Beenden. Ein fremder Tag
//   in der Datei zählt nicht (YouTubeQuota::restore). Die Abfragen buchen ohne Änderung des Zustands;
//   darum prüft der Kern alle kQuotaCheckMs, ob sich der Verbrauch geändert hat, und meldet ihn dann.
// - Nie im Protokoll: Token, Secret, Adresse der Zustimmung.
class YouTubeCore : public QObject
{
    Q_OBJECT

public:
    struct Options
    {
        QString settingsDir; // Ordner von kern.ini: dort liegen die .cred-Dateien
        QString dataDir;     // Datenordner: youtube-kontingent.json; leer = nicht ablegen
        dss::youtube::Endpoints endpoints = dss::youtube::Endpoints::google();
        QString credsProgram = QStringLiteral("systemd-creds");
    };
    static constexpr int kQuotaCheckMs = 5 * 1000;
    static constexpr int kQuotaSaveMs = 60 * 1000;

    YouTubeCore(dss::events::EventBus *bus, const Options &options, QObject *parent = nullptr);
    ~YouTubeCore() override;

    // Werte aus kern.ini [youtube]. Neue Client-ID: neu laden (eine laufende Anmeldung endet).
    void configure(bool enabled, const QString &clientId, int dailyLimit);
    bool isActive() const { return m_active; }

    // Client Secret: nur «gesetzt ja/nein» geht hinaus. done(Meldung): leer = verschlüsselt gespeichert.
    bool clientSecretSet() const;
    void writeClientSecret(const QString &secret, std::function<void(const QString &)> done);
    bool removeClientSecret(QString *error);

    // Anfragen des Fensters; leer = angenommen, sonst die Meldung auf Deutsch.
    QString startLogin();
    QString cancelLogin();
    QString logout();

    dss::youtube::YouTubeAuth *auth() const { return m_auth; }
    dss::youtube::YouTubeLiveChat *chat() const { return m_chat; }
    const dss::youtube::YouTubeQuota &quota() const { return m_quota; }

    // Verbrauch sofort ablegen (Beenden des Kerns).
    void flush();

signals:
    // Anmeldung, Live-Chat oder Kontingent haben sich geändert.
    void changed();

private:
    void activate();
    void deactivate();
    void loadQuota();
    void onChanged();
    void checkQuota();

    Options m_options;
    QNetworkAccessManager *m_network;
    std::unique_ptr<dss::SecretStore> m_tokenStore;
    std::unique_ptr<dss::SecretStore> m_secretStore;
    dss::youtube::YouTubeQuota m_quota;
    dss::youtube::YouTubeAuth *m_auth;
    dss::youtube::YouTubeLiveChat *m_chat;
    QTimer *m_quotaTimer;
    int m_reportedUsed = -1; // zuletzt mit changed() gemeldeter Verbrauch
    QDateTime m_savedAt;     // letzte Ablage (UTC)
    bool m_enabled = false;
    bool m_active = false;
    QString m_clientId;
    QString m_clientSecret;
    quint64 m_generation = 0;
    // zuletzt abgelegter Stand (Tag, Einheiten, quotaExceeded)
    QDate m_savedDay;
    int m_savedUsed = -1;
    bool m_savedExceeded = false;
};
