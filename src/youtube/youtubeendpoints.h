#pragma once

#include <QString>
#include <QUrl>

// Adressen von Google für die Anbindung an YouTube (P16 A10, Plan 6). Für Tests lassen sie sich
// durch einen Testserver ersetzen (tests/youtubetestserver.h); die Prüfung «nur 127.0.0.1» macht der
// Kern bei --youtube-testserver (A12).
//
// Quellen (A10 ohne Netz gebaut, Adressen aus der Recherche build/vorlage-p16/recherche-apis.md,
// Thema 3, dort als [Wissen] markiert; vor der ersten echten Anmeldung an der Quelle prüfen):
//   https://developers.google.com/identity/protocols/oauth2/native-app (accounts.google.com/o/oauth2/v2/auth,
//     oauth2.googleapis.com/token, oauth2.googleapis.com/revoke)
//   https://developers.google.com/youtube/v3/docs/channels/list (www.googleapis.com/youtube/v3/channels)

namespace dss::youtube {

struct Endpoints
{
    QUrl accounts; // Zustimmung im Browser: <accounts>/o/oauth2/v2/auth
    QUrl oauth;    // Token: <oauth>/token, /revoke
    QUrl api;      // Data API: <api>/youtube/v3/…

    static Endpoints google()
    {
        return {QUrl(QStringLiteral("https://accounts.google.com")), QUrl(QStringLiteral("https://oauth2.googleapis.com")),
                QUrl(QStringLiteral("https://www.googleapis.com"))};
    }
    // Ein Testserver für alles (HTTP unter base).
    static Endpoints testServer(const QUrl &base) { return {base, base, base}; }

    QUrl accountsUrl(const QString &path) const { return withPath(accounts, path); }
    QUrl oauthUrl(const QString &path) const { return withPath(oauth, path); }
    QUrl apiUrl(const QString &path) const { return withPath(api, path); }

private:
    static QUrl withPath(QUrl base, const QString &path)
    {
        base.setPath(path);
        return base;
    }
};

} // namespace dss::youtube
