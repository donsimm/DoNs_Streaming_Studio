#pragma once

#include "backgroundfiles.h"
#include "clockreport.h"
#include "mediapatch.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QHostAddress>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QUuid>

#include <functional>
#include <memory>
#include <optional>

class QFile;
class QTcpServer;
class QTcpSocket;
class QTimer;

namespace dss {

class OverlayLiveState;
class OverlayStore;
struct HttpRequest;

// Overlay-Server im Kern (P10, Teil A; Schalter DSS_CORE_OVERLAY_SERVER). Liefert jedem Overlay
// eine Webseite (zweiter Zeichner, web/overlay.html) für die Browserquelle in OBS.
//
// Technik (Begründung im P10-Bericht): eigener kleiner HTTP/1.1-Server auf QTcpServer (Qt
// Network ist schon da, kein neues Paket) und Server-Sent Events für Änderungen (der Kern schickt
// nur zur Seite; EventSource verbindet sich von selbst neu). Qt HttpServer und Qt WebSockets sind
// auf dem Studio-PC nicht installiert (Regel 5).
//
// Lauscht nur auf IPv4: 127.0.0.1 und die Adresse im Heimnetz, je ein QTcpServer mit dieser
// Adresse (nie QHostAddress::Any, das auch IPv6 annimmt).
// https://doc.qt.io/qt-6.8/qtcpserver.html#listen, https://doc.qt.io/qt-6.8/qhostaddress.html
//
// Adressen: /o/<adresse>/<token>/ (Seite), …/overlay.js, …/events (Server-Sent Events),
// …/media/<sha256>.<endung> (nur Dateien dieses Overlays), …/report (Meldungen der Seite).
// Unbekannte Adresse oder falscher Token: leere, durchsichtige Seite (Ereignisse: «gone»),
// Protokoll ohne Token. docs/08-kern-schnittstelle.md, «Overlay-Server».
// P12b b4: …/clock (POST, JSON, Lage der Videos für den Ton, Format in clockreport.h, Grenze je
// Seite) und …/events/<page> (Ereignisse mit Kennung der Seite: pageOpened, pageClosed).
// Rückfall nach M3: «obs_active» ({"active": true|false}) an eine Seite, sendPageEvent.
// P14 d: Laufzustand (overlaylivestate.h) als «event: live» an die Seiten des Overlays und
// …/live/<sha256>.<endung> (geladene Profilbilder, nur an Overlays, deren Laufzustand sie zeigt).
// P16 A3: …/chat-bild/<key> (Emotes und GIFs des Chats) und …/symbol/<name> (Plattform-Symbole).
// P16 A5: Stand der Chat-Quellen als «event: chat» (Options::chatData).
// P16 B2: …/hintergrund/<sha256>.<jpg|png> (Bilder des Nutzers, nur an Overlays mit Hintergrund).
// Server-Sent Events: https://html.spec.whatwg.org/multipage/server-sent-events.html
class OverlayServer : public QObject
{
    Q_OBJECT

public:
    // P16 A3: Bild des Chats im Arbeitsspeicher. store = false: die Seite darf es nicht
    // zwischenspeichern (GIFs, Giphy: «Do not … cache or store copies»).
    struct ChatImage
    {
        QByteArray bytes;
        QByteArray contentType;
        bool store = true;
    };

    struct Options
    {
        QString webDir;       // Ordner mit overlay.html und overlay.js
        QString installedDir; // Version im Einsatz (Meldung «Port belegt»)
        QString procRoot = QStringLiteral("/proc");
        int retryIntervalMs = 2000; // Adresse wieder da? Port frei?
        int heartbeatMs = 15000;    // Kommentarzeile an die Seiten (tote Verbindungen erkennen)
        int invalidHintMs = 30000;  // so lange zeigt das Fenster den Hinweis «ungültige Adresse»
        // Adressen dieses PCs (Tests: eigene Liste).
        std::function<QList<QHostAddress>()> localAddresses;
        // Ausrichtung eines Videos aus der Display-Matrix (1 bis 8, dss_media); leer = 1.
        std::function<int(const QString &path)> videoOrientation;
        // P16 A3: Bilder des Chats (…/chat-bild/<key>, key = SHA-256 der echten Adresse, hex) vom
        // Kern; leer = 404. Symbole (…/symbol/twitch-farbig.svg, …/symbol/youtube-farbig.svg) aus
        // dem ersten Ordner von symbolDirs, der sie hat. Beides nur für Overlays mit Chat-Quelle.
        std::function<std::optional<ChatImage>(const QUuid &overlayId, const QString &key)> chatImage;
        QStringList symbolDirs;
        // P16 A5: Stand der Chat-Quellen eines Overlays für «event: chat» ({"sources": {…}}); leer =
        // keine Chat-Quelle, dann kein Ereignis
        std::function<QJsonObject(const QUuid &overlayId)> chatData;
    };

    struct Status
    {
        QStringList listening;  // «127.0.0.1:8081», …
        QStringList problems;   // Port belegt, Adresse fehlt, …
        QString invalidUse;     // Hinweis: eine Browserquelle benutzt eine ungültige Adresse
        QHash<QUuid, int> pages; // verbundene Seiten je Overlay
        bool operator==(const Status &) const = default;
    };

    OverlayServer(const OverlayStore *store, const Options &options, QObject *parent = nullptr);
    ~OverlayServer() override;

    // Startet (oder nach einer Änderung neu) auf dem Port, auf 127.0.0.1 und homeAddress (leer =
    // nur 127.0.0.1).
    void configure(int port, const QString &homeAddress);
    void stop();

    // Nach Änderungen im Kern: ganzes Overlay an seine Seiten (K-02); neue Adresse, neuer Token
    // oder gelöschtes Overlay: «gone» an die Seiten der alten Adresse.
    void overlayChanged(const QUuid &overlayId);
    void overlayRemoved(const QUuid &overlayId);
    void tokenChanged(const QUuid &overlayId);
    // Nach dem Neu laden des Datenordners: alle Seiten prüfen.
    void allChanged();
    // P12b: Ereignis an die Seite mit dieser Kennung (…/events/<page>), z. B. «obs_active».
    // false: Seite nicht (mehr) verbunden.
    bool sendPageEvent(const QUuid &overlayId, const QString &page, const QByteArray &event,
                       const QJsonObject &data);

    // P14 d: Laufzustand der Overlays (nullptr = keiner); liveChanged nach jeder Änderung.
    void setLiveState(const OverlayLiveState *live) { m_live = live; }
    void liveChanged(const QUuid &overlayId);
    // P16 A5: Stand der Chat-Quellen geändert: «event: chat» an die Seiten des Overlays
    void chatChanged(const QUuid &overlayId);

    // P16 B2: Bilder des Hintergrunds (nullptr = keine). Geliefert unter
    // …/hintergrund/<sha256>.<jpg|png> nur an Overlays mit einer Hintergrund-Quelle; nach jeder
    // Änderung bekommen deren Seiten das Overlay neu (pageData mit «background»).
    void setBackgroundFiles(BackgroundFileWatcher *files);
    // P16 B6: Farbwahl als «event: hue» ({"hue", "from_hue", "transition_ms", "elapsed_ms"}) an die
    // Seiten der Overlays mit Hintergrund-Quelle: beim Verbinden und nach hueChanged(). hue liefert
    // den Stand zum Zeitpunkt des Sendens (elapsed_ms); ohne Aufruf kein Ereignis. Seit P17 B1 dazu
    // "mode", "cycle_ms", "anchor_hue", "anchor_elapsed_ms", "clock_ms" (der Server reicht sie durch).
    void setHueSource(std::function<QJsonObject()> hue) { m_hue = std::move(hue); }
    void hueChanged();

    Status status() const { return m_status; }
    int port() const { return m_port; }

    // Daten für die Seite: Overlay im Format der Datei, Ausrichtung der Bilder und Videos,
    // Zeilenmasse der Schriften (für Tests öffentlich). P16 B2: Mit Hintergrund-Quelle dazu
    // «background»: {"image", "waves", "glow"} je Verweis "hintergrund/…" oder null.
    QJsonObject pageData(const QUuid &overlayId);
    // P14 d: Laufzustand für die Seite (event: live): {"elements": {"<Quelle>": {"visible",
    // "text", "image"}}, "media": {"<Pfad>": {"orientation"}}}; Bilder als Pfad der Seite
    // (media/… bzw. live/…).
    QJsonObject liveData(const QUuid &overlayId);

signals:
    void statusChanged();
    // P12b b4: Meldung der Seite über …/clock, geprüft und innerhalb der Grenze; arrivalNs gesetzt.
    void clockReported(const QUuid &overlayId, const dss::ClockReport &report);
    // Ereignisse mit Kennung der Seite (…/events/<page>) beginnen bzw. enden (Verbindung zu,
    // «gone», Server neu gestartet). Ohne Kennung (…/events) kein Signal.
    void pageOpened(const QUuid &overlayId, const QString &page);
    void pageClosed(const QUuid &overlayId, const QString &page);

private:
    struct Connection;

    void listenAll();
    void retry();
    void updateStatus();
    void onNewConnection(QTcpServer *server);
    void onReadyRead(QTcpSocket *socket);
    void onBytesWritten(QTcpSocket *socket);
    void onDisconnected(QTcpSocket *socket);
    void handle(QTcpSocket *socket, Connection &c, const HttpRequest &request);
    void handleOverlay(QTcpSocket *socket, Connection &c, const HttpRequest &request,
                       const QUuid &overlayId, const QString &rest);
    void handleInvalid(QTcpSocket *socket, Connection &c, const HttpRequest &request,
                       const QString &address, const QString &rest);
    void respond(QTcpSocket *socket, Connection &c, const HttpRequest &request, int status,
                 const QByteArray &type, const QByteArray &body,
                 const QList<std::pair<QByteArray, QByteArray>> &extra = {});
    void sendFile(QTcpSocket *socket, Connection &c, const HttpRequest &request, const QString &path,
                  const BytePatches &patches, bool immutable);
    void continueFile(QTcpSocket *socket, Connection &c);
    void finishResponse(QTcpSocket *socket, Connection &c);
    void handleClock(QTcpSocket *socket, Connection &c, const HttpRequest &request, const QUuid &overlayId);
    void noteClockRejected(const QString &address, const QString &reason);
    void startEvents(QTcpSocket *socket, Connection &c, const QUuid &overlayId, const QString &page);
    void sendGone(QTcpSocket *socket);
    void sendOverlayEvent(QTcpSocket *socket, Connection &c);
    void sendLiveEvent(QTcpSocket *socket, Connection &c);
    void sendChatEvent(QTcpSocket *socket, const Connection &c);
    void checkStreams(const QUuid &overlayId);
    void heartbeat();
    void noteInvalid(const QTcpSocket *socket, const QString &address);
    QString mediaPath(const QString &reference) const;
    int orientationOf(const QString &reference);
    const BytePatches &patchesOf(const QString &reference);

    const OverlayStore *m_store;
    const OverlayLiveState *m_live = nullptr;
    QPointer<BackgroundFileWatcher> m_backgroundFiles; // P16 B2
    std::function<QJsonObject()> m_hue;                // P16 B6
    void sendHueEvent(QTcpSocket *socket, const Connection &c);
    Options m_options;
    int m_port = 0;
    QString m_homeAddress;
    QList<QTcpServer *> m_servers;
    QStringList m_listenProblems; // aus dem letzten Versuch
    bool m_homeListening = false;
    bool m_loopbackListening = false;
    QTimer *m_retryTimer = nullptr;
    QTimer *m_heartbeatTimer = nullptr;
    QHash<QTcpSocket *, std::shared_ptr<Connection>> m_connections;
    Status m_status;
    // Hinweis «ungültige Adresse»: letzter Zugriff; Protokoll höchstens einmal pro Minute je
    // Gegenstelle und Adresse.
    QElapsedTimer m_lastInvalid;
    QString m_lastInvalidText;
    QHash<QString, QElapsedTimer> m_invalidLogged;
    QElapsedTimer m_reportWindow;
    int m_reportsInWindow = 0;
    // P12b b4: Grenze je Seite für …/clock; abgewiesene Meldungen höchstens alle 10 s ins Protokoll
    ClockLimiter m_clockLimiter;
    QElapsedTimer m_clockRejectLog;
    int m_clockRejected = 0;
    QHash<QString, int> m_orientations; // nach Verweis media/…
    QHash<QString, BytePatches> m_patches;
};

} // namespace dss
