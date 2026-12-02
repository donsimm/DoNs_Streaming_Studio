#include "overlayserver.h"

#include "browsersource.h"
#include "configpaths.h"
#include "httpmessage.h"
#include "imageorientation.h"
#include "overlayjson.h"
#include "overlaylivestate.h"
#include "overlaystore.h"
#include "portowner.h"
#include "sourcegeometry.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkInterface>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <algorithm>
#include <chrono>

namespace dss {

namespace {

// Dateien werden in Stücken geschickt; neues Stück erst, wenn weniger als kLowWater unterwegs ist.
constexpr qint64 kChunkBytes = 256 * 1024;
constexpr qint64 kLowWater = 512 * 1024;
// Höchstens so viele Meldungen der Seiten pro Minute ins Protokoll.
constexpr int kMaxReportsPerMinute = 20;
constexpr qsizetype kMaxReportChars = 300;
constexpr qint64 kInvalidLogIntervalMs = 60 * 1000;
constexpr qint64 kClockRejectLogIntervalMs = 10 * 1000;

// steady_clock (CLOCK_MONOTONIC), dieselbe Uhr wie der Mischer (src/audio/mixer.h)
qint64 steadyNowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Leere, durchsichtige Seite für unbekannte Adressen (Teil A 5). Neu laden alle 10 s, damit das
// Fenster den Hinweis zeigt, solange die Browserquelle die alte Adresse benutzt.
const QByteArray kEmptyPage =
    "<!doctype html><html><head><meta charset=\"utf-8\"><meta http-equiv=\"refresh\" content=\"10\">"
    "<style>html,body{margin:0;background:transparent}</style></head><body></body></html>\n";

// Teile einer Adresse: nur Zeichen, die addressFromName erzeugt.
bool plausibleAddress(const QString &address)
{
    static const QRegularExpression pattern(QStringLiteral("^[a-z0-9-]{1,200}$"));
    return pattern.match(address).hasMatch();
}

QString peerText(const QTcpSocket *socket)
{
    QHostAddress a = socket->peerAddress();
    bool ok = false;
    const QHostAddress v4(a.toIPv4Address(&ok));
    return ok ? v4.toString() : a.toString();
}

const QList<std::pair<QByteArray, QByteArray>> kNoStore = {{"Cache-Control", "no-store"}};

// P16 B2: Overlay mit Hintergrund-Quelle (bekommt die Bilder des Nutzers)?
bool hasBackgroundSource(const Overlay &overlay)
{
    return std::any_of(overlay.sources.cbegin(), overlay.sources.cend(),
                       [](const Source &s) { return s.kind == SourceKind::Background; });
}

// P17 G2: Overlay mit einer Quelle, deren Farbe dem Regler folgt (Hintergrund oder Farbfläche)?
// Nur diese bekommen SSE «hue».
bool followsColorVote(const Overlay &overlay)
{
    return std::any_of(overlay.sources.cbegin(), overlay.sources.cend(), [](const Source &s) {
        return s.kind == SourceKind::Background || s.kind == SourceKind::ColorArea;
    });
}

// P14 d: Pfad der Seite für ein Bild des Laufzustands («live-bilder/x» im Datenordner → «live/x»)
QString livePagePath(const QString &reference)
{
    const QString dir = QString::fromLatin1(kLiveImageDir) + QLatin1Char('/');
    return reference.startsWith(dir) ? QStringLiteral("live/") + reference.mid(dir.size()) : reference;
}

// Name eines geladenen Profilbilds (overlaylivestate.cpp): SHA-256 und Endung
bool plausibleLiveImage(const QString &name)
{
    static const QRegularExpression pattern(QStringLiteral("^[0-9a-f]{64}\\.(png|jpg)$"));
    return pattern.match(name).hasMatch();
}

} // namespace

struct OverlayServer::Connection
{
    QByteArray buffer;
    QString peer;
    qint64 arrivalNs = 0; // letzte Daten eingetroffen (steady_clock), für …/clock
    bool keepAlive = true;
    bool closing = false;
    // Datei wird geschickt
    std::unique_ptr<QFile> file;
    qint64 position = 0;
    qint64 remaining = 0;
    BytePatches patches;
    // Server-Sent Events
    bool events = false;
    QUuid overlayId;
    QString address;
    QString token;
    QString page; // Kennung der Seite aus …/events/<page> (P12b b4), sonst leer
    QByteArray lastData;
    QByteArray lastLive; // P14 d: zuletzt geschickter Laufzustand
};

OverlayServer::OverlayServer(const OverlayStore *store, const Options &options, QObject *parent)
    : QObject(parent)
    , m_store(store)
    , m_options(options)
    , m_retryTimer(new QTimer(this))
    , m_heartbeatTimer(new QTimer(this))
{
    if (!m_options.localAddresses)
        m_options.localAddresses = [] { return QNetworkInterface::allAddresses(); };
    m_retryTimer->setInterval(m_options.retryIntervalMs);
    connect(m_retryTimer, &QTimer::timeout, this, &OverlayServer::retry);
    m_heartbeatTimer->setInterval(m_options.heartbeatMs);
    connect(m_heartbeatTimer, &QTimer::timeout, this, &OverlayServer::heartbeat);
    m_reportWindow.start();
}

OverlayServer::~OverlayServer()
{
    stop();
}

void OverlayServer::stop()
{
    m_retryTimer->stop();
    m_heartbeatTimer->stop();
    const QList<QTcpSocket *> sockets = m_connections.keys();
    m_connections.clear();
    for (QTcpSocket *s : sockets) {
        s->disconnect(this);
        s->abort();
        s->deleteLater();
    }
    qDeleteAll(m_servers);
    m_servers.clear();
    m_homeListening = false;
    m_loopbackListening = false;
}

void OverlayServer::configure(int port, const QString &homeAddress)
{
    if (port == m_port && homeAddress == m_homeAddress && !m_servers.isEmpty())
        return;
    // Seiten mit Kennung verlieren ihre Ereignisse (P12b b4: Stopp des Tons). Nicht in stop(), das
    // auch der Destruktor ruft.
    QList<std::pair<QUuid, QString>> closed;
    for (const auto &c : std::as_const(m_connections)) {
        if (!c->page.isEmpty())
            closed.append({c->overlayId, c->page});
    }
    stop();
    for (const auto &[overlayId, page] : std::as_const(closed))
        emit pageClosed(overlayId, page);
    m_port = port;
    m_homeAddress = homeAddress;
    m_listenProblems.clear();
    listenAll();
    m_retryTimer->start();
    m_heartbeatTimer->start();
    updateStatus();
}

void OverlayServer::listenAll()
{
    const auto listenOn = [&](const QHostAddress &address, bool *flag) {
        if (*flag)
            return;
        auto *server = new QTcpServer(this);
        if (!server->listen(address, quint16(m_port))) {
            QString problem;
            if (server->serverError() == QAbstractSocket::AddressInUseError)
                problem = portBusyMessage(m_port, findPortOwner(m_port, m_options.procRoot),
                                          m_options.installedDir);
            else
                problem = QStringLiteral("Der Overlay-Server kann nicht auf %1:%2 lauschen: %3")
                              .arg(address.toString()).arg(m_port).arg(server->errorString());
            if (!m_listenProblems.contains(problem)) {
                m_listenProblems.append(problem);
                qWarning("Overlay-Server: %s", qPrintable(problem));
            }
            delete server;
            return;
        }
        connect(server, &QTcpServer::newConnection, this, [this, server] { onNewConnection(server); });
        m_servers.append(server);
        *flag = true;
        qInfo("Overlay-Server lauscht auf %s:%d", qPrintable(address.toString()), m_port);
    };
    m_listenProblems.clear();
    listenOn(QHostAddress(QHostAddress::LocalHost), &m_loopbackListening);
    if (m_homeAddress.isEmpty())
        return;
    const QHostAddress home(m_homeAddress);
    if (m_options.localAddresses().contains(home))
        listenOn(home, &m_homeListening);
}

void OverlayServer::retry()
{
    const bool homePresent = !m_homeAddress.isEmpty()
                             && m_options.localAddresses().contains(QHostAddress(m_homeAddress));
    if (!m_loopbackListening || (homePresent && !m_homeListening)) {
        const bool homeBefore = m_homeListening;
        listenAll();
        if (m_homeListening && !homeBefore)
            qInfo("Overlay-Server: Adresse im Heimnetz %s ist da", qPrintable(m_homeAddress));
    }
    updateStatus();
}

void OverlayServer::updateStatus()
{
    Status s;
    for (const QTcpServer *server : std::as_const(m_servers))
        s.listening.append(QStringLiteral("%1:%2").arg(server->serverAddress().toString()).arg(m_port));
    s.problems = m_listenProblems;
    if (m_homeAddress.isEmpty()) {
        s.problems.append(QStringLiteral("Keine Adresse im Heimnetz eingestellt. Die Browserquelle ist "
                                         "nur auf diesem PC erreichbar (127.0.0.1)."));
    } else if (!m_options.localAddresses().contains(QHostAddress(m_homeAddress))) {
        s.problems.append(QStringLiteral("Die Adresse im Heimnetz %1 ist auf diesem PC gerade nicht "
                                         "vorhanden (Netzwerkkabel?). Der Overlay-Server lauscht bis dahin "
                                         "nur auf 127.0.0.1 und startet auf %1 von selbst, sobald sie da ist.")
                              .arg(m_homeAddress));
    }
    if (m_lastInvalid.isValid() && m_lastInvalid.elapsed() < m_options.invalidHintMs)
        s.invalidUse = m_lastInvalidText;
    for (const auto &c : std::as_const(m_connections)) {
        if (c->events)
            s.pages[c->overlayId] += 1;
    }
    if (s == m_status)
        return;
    m_status = s;
    emit statusChanged();
}

void OverlayServer::onNewConnection(QTcpServer *server)
{
    while (QTcpSocket *socket = server->nextPendingConnection()) {
        auto c = std::make_shared<Connection>();
        c->peer = peerText(socket);
        m_connections.insert(socket, c);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { onReadyRead(socket); });
        connect(socket, &QTcpSocket::bytesWritten, this, [this, socket] { onBytesWritten(socket); });
        connect(socket, &QTcpSocket::disconnected, this, [this, socket] { onDisconnected(socket); });
    }
}

void OverlayServer::onDisconnected(QTcpSocket *socket)
{
    const std::shared_ptr<Connection> c = m_connections.take(socket);
    socket->deleteLater();
    if (c && c->events) {
        qInfo("Browserquelle getrennt: %s von %s", qPrintable(browserSourceLogPath(c->address)),
              qPrintable(c->peer));
        updateStatus();
    }
    // Auch nach «gone» (events dann schon false)
    if (c && !c->page.isEmpty())
        emit pageClosed(c->overlayId, c->page);
}

void OverlayServer::onReadyRead(QTcpSocket *socket)
{
    const std::shared_ptr<Connection> c = m_connections.value(socket);
    if (!c)
        return;
    c->arrivalNs = steadyNowNs();
    c->buffer.append(socket->readAll());
    // Eine Antwort nach der anderen: Während eine Datei läuft oder Ereignisse fliessen, warten
    // weitere Anfragen im Puffer.
    while (!c->file && !c->events && !c->closing) {
        HttpRequest request;
        const ParseResult r = takeHttpRequest(&c->buffer, &request);
        if (r == ParseResult::Incomplete)
            return;
        if (r == ParseResult::Invalid) {
            c->keepAlive = false;
            HttpRequest bad;
            bad.version = "HTTP/1.1";
            respond(socket, *c, bad, 400, "text/plain; charset=utf-8", "Ungültige Anfrage\n", kNoStore);
            return;
        }
        c->keepAlive = request.keepAlive();
        handle(socket, *c, request);
    }
}

void OverlayServer::onBytesWritten(QTcpSocket *socket)
{
    const std::shared_ptr<Connection> c = m_connections.value(socket);
    if (c && c->file)
        continueFile(socket, *c);
}

void OverlayServer::handle(QTcpSocket *socket, Connection &c, const HttpRequest &request)
{
    if (request.method != "GET" && request.method != "HEAD" && request.method != "POST") {
        c.keepAlive = false;
        respond(socket, c, request, 405, "text/plain; charset=utf-8", "", kNoStore);
        return;
    }
    const QString target = QString::fromUtf8(QByteArray::fromPercentEncoding(request.target));
    if (!target.startsWith(QLatin1String("/o/"))) {
        // Nicht die Adresse einer Browserquelle (zum Beispiel /favicon.ico): leer, ohne Hinweis.
        if (target == QLatin1String("/"))
            respond(socket, c, request, 200, "text/html; charset=utf-8", kEmptyPage, kNoStore);
        else
            respond(socket, c, request, 404, "text/plain; charset=utf-8", "", kNoStore);
        return;
    }
    // /o/<adresse>/<token>/<rest>
    const QStringList parts = target.mid(3).split(QLatin1Char('/'));
    const QString address = parts.value(0);
    const QString token = parts.value(1);
    const QString rest = parts.size() > 2 ? parts.mid(2).join(QLatin1Char('/')) : QString();
    const Overlay *overlay = plausibleAddress(address) ? m_store->overlayByAddress(address) : nullptr;
    // Immer vergleichen, auch ohne Overlay (gleiche Laufzeit), mit gleichbleibender Laufzeit.
    const QString expected = overlay ? m_store->token(overlay->id) : QString(43, QLatin1Char('-'));
    const bool tokenMatches = constantTimeEquals(token.toUtf8(), expected.toUtf8());
    const bool valid = overlay && !expected.isEmpty() && tokenMatches;
    if (!valid) {
        handleInvalid(socket, c, request, address, rest);
        return;
    }
    if (parts.size() == 2) {
        // Ohne «/» am Ende: relative Verweise der Seite gingen sonst ins Leere.
        respond(socket, c, request, 302, "", "",
                {{"Location", request.target + "/"}, {"Cache-Control", "no-store"}});
        return;
    }
    handleOverlay(socket, c, request, overlay->id, rest);
}

void OverlayServer::handleInvalid(QTcpSocket *socket, Connection &c, const HttpRequest &request,
                                  const QString &address, const QString &rest)
{
    noteInvalid(socket, address);
    if (rest == QLatin1String("events") || rest.startsWith(QLatin1String("events/"))) {
        // Die Seite der alten Adresse lädt neu und bekommt die leere Seite (auch mit Kennung der
        // Seite, P12b b4).
        socket->write(responseHead(200, "text/event-stream", -1,
                                   {{"Cache-Control", "no-store"}, {"Connection", "close"}}));
        sendGone(socket);
        c.closing = true;
        socket->disconnectFromHost();
        return;
    }
    if (rest.isEmpty())
        respond(socket, c, request, 200, "text/html; charset=utf-8", kEmptyPage, kNoStore);
    else
        respond(socket, c, request, 404, "text/plain; charset=utf-8", "", kNoStore);
}

void OverlayServer::handleOverlay(QTcpSocket *socket, Connection &c, const HttpRequest &request,
                                  const QUuid &overlayId, const QString &rest)
{
    if (request.method == "POST") {
        if (rest == QLatin1String("clock")) {
            handleClock(socket, c, request, overlayId);
            return;
        }
        if (rest != QLatin1String("report")) {
            respond(socket, c, request, 405, "text/plain; charset=utf-8", "", kNoStore);
            return;
        }
        // Meldung der Seite (zum Beispiel Video nicht abspielbar, Teil B 4), begrenzt.
        if (m_reportWindow.elapsed() > 60 * 1000) {
            m_reportWindow.restart();
            m_reportsInWindow = 0;
        }
        if (++m_reportsInWindow <= kMaxReportsPerMinute) {
            QString text = QString::fromUtf8(request.body).left(kMaxReportChars);
            text.replace(QRegularExpression(QStringLiteral("[\\x00-\\x1f]")), QStringLiteral(" "));
            const Overlay *o = m_store->overlay(overlayId);
            qWarning("Browserquelle %s meldet: %s", qPrintable(browserSourceLogPath(o->address)),
                     qPrintable(text));
        }
        respond(socket, c, request, 204, "", "", kNoStore);
        return;
    }
    if (rest == QLatin1String("clock")) {
        respond(socket, c, request, 405, "text/plain; charset=utf-8", "", kNoStore);
        return;
    }
    // Dateien der Seite (P16 G2: chat.js und hintergrund.js für die Arten chat und background).
    // Eigene Pfade der Spuren P16 A (chat-bild/, symbol/) und P16 B (hintergrund/) stehen als je
    // ein eigener Block nach media/. P17 G2: regler.js (gemeinsame Rechnung des Reglers) und
    // farbflaeche.js (Art color_area).
    static const QStringList pageFiles = {QStringLiteral("overlay.js"), QStringLiteral("chat.js"),
                                          QStringLiteral("hintergrund.js"),
                                          QStringLiteral("regler.js"),
                                          QStringLiteral("farbflaeche.js")};
    if (rest.isEmpty() || pageFiles.contains(rest)) {
        const QString name = rest.isEmpty() ? QStringLiteral("overlay.html") : rest;
        sendFile(socket, c, request, m_options.webDir + QLatin1Char('/') + name, {}, false);
        return;
    }
    if (rest == QLatin1String("events") || rest.startsWith(QLatin1String("events/"))) {
        // P12b b4: …/events/<page> mit Kennung der Seite (clockreport.h)
        const QString page = rest.mid(7);
        if (!page.isEmpty() && !validClockPage(page)) {
            respond(socket, c, request, 404, "text/plain; charset=utf-8", "", kNoStore);
            return;
        }
        if (request.method != "GET") {
            respond(socket, c, request, 405, "text/plain; charset=utf-8", "", kNoStore);
            return;
        }
        startEvents(socket, c, overlayId, page);
        return;
    }
    if (rest.startsWith(QLatin1String("media/"))) {
        // Nur Dateien, die dieses Overlay benutzt (kein Zugriff auf andere Dateien), seit P14 d auch
        // über seinen Laufzustand.
        const Overlay *o = m_store->overlay(overlayId);
        bool used = m_live && m_live->usesImage(overlayId, rest);
        for (const Source &s : o->sources)
            used = used || sourceMediaReferences(s).contains(rest);
        if (used && !rest.contains(QLatin1String(".."))) {
            sendFile(socket, c, request, mediaPath(rest), patchesOf(rest), true);
            return;
        }
    }
    if (rest.startsWith(QLatin1String("hintergrund/")) && m_backgroundFiles) {
        // P16 B2: Bilder des Nutzers, nur an Overlays mit Hintergrund-Quelle; der Name enthält die
        // Prüfsumme, darum Cache-Control wie media/.
        const QString path = hasBackgroundSource(*m_store->overlay(overlayId))
                                 ? m_backgroundFiles->pathFor(rest)
                                 : QString();
        if (!path.isEmpty()) {
            sendFile(socket, c, request, path, {}, true);
            return;
        }
    }
    if (rest.startsWith(QLatin1String("live/"))) {
        // P14 d: geladene Profilbilder, nur solange der Laufzustand dieses Overlays sie zeigt
        const QString name = rest.mid(5);
        const QString reference = QString::fromLatin1(kLiveImageDir) + QLatin1Char('/') + name;
        if (m_live && plausibleLiveImage(name) && m_live->usesImage(overlayId, reference)) {
            sendFile(socket, c, request, mediaPath(reference), patchesOf(reference), true);
            return;
        }
    }
    // P16 A3: Bilder und Symbole des Chats, nur für Overlays mit Chat-Quelle (Plan P16, 4.5)
    if (rest.startsWith(QLatin1String("chat-bild/")) || rest.startsWith(QLatin1String("symbol/"))) {
        const Overlay *o = m_store->overlay(overlayId);
        const bool hasChat = std::any_of(o->sources.cbegin(), o->sources.cend(),
                                         [](const Source &s) { return s.kind == SourceKind::Chat; });
        if (hasChat && rest.startsWith(QLatin1String("chat-bild/")) && m_options.chatImage) {
            if (const std::optional<ChatImage> image = m_options.chatImage(overlayId, rest.mid(10))) {
                // Der Schlüssel ist die Adresse; ein Emote ändert sich darunter kaum, ein GIF bleibt
                // nur im Arbeitsspeicher
                respond(socket, c, request, 200, image->contentType, image->bytes,
                        {{"Cache-Control", image->store ? "max-age=86400" : "no-store"}});
                return;
            }
        }
        static const QStringList symbols = {QStringLiteral("twitch-farbig.svg"), QStringLiteral("youtube-farbig.svg")};
        const QString name = rest.mid(7);
        if (hasChat && rest.startsWith(QLatin1String("symbol/")) && symbols.contains(name)) {
            const QString path = findSymbolFile(name, m_options.symbolDirs);
            if (!path.isEmpty()) {
                sendFile(socket, c, request, path, {}, false);
                return;
            }
        }
    }
    respond(socket, c, request, 404, "text/plain; charset=utf-8", "", kNoStore);
}

void OverlayServer::respond(QTcpSocket *socket, Connection &c, const HttpRequest &request, int status,
                            const QByteArray &type, const QByteArray &body,
                            const QList<std::pair<QByteArray, QByteArray>> &extra)
{
    auto headers = extra;
    if (!c.keepAlive)
        headers.append(std::pair<QByteArray, QByteArray>("Connection", "close"));
    socket->write(responseHead(status, type, body.size(), headers));
    if (request.method != "HEAD")
        socket->write(body);
    finishResponse(socket, c);
}

void OverlayServer::finishResponse(QTcpSocket *socket, Connection &c)
{
    if (!c.keepAlive) {
        c.closing = true;
        socket->disconnectFromHost();
        return;
    }
    // Nächste Anfrage im Puffer (Keep-Alive)
    if (!c.buffer.isEmpty())
        QTimer::singleShot(0, this, [this, socket] {
            if (m_connections.contains(socket))
                onReadyRead(socket);
        });
}

void OverlayServer::sendFile(QTcpSocket *socket, Connection &c, const HttpRequest &request,
                             const QString &path, const BytePatches &patches, bool immutable)
{
    auto file = std::make_unique<QFile>(path);
    if (!file->open(QIODevice::ReadOnly)) {
        respond(socket, c, request, 404, "text/plain; charset=utf-8", "", kNoStore);
        return;
    }
    const qint64 size = file->size();
    const QByteArray type = contentTypeForSuffix(QFileInfo(path).suffix());
    // Dateien in media/ heissen nach ihrem Inhalt (SHA-256) und ändern sich nie.
    QList<std::pair<QByteArray, QByteArray>> headers = {
        {"Accept-Ranges", "bytes"},
        {"Cache-Control", immutable ? "max-age=31536000, immutable" : "no-cache"}};
    if (!c.keepAlive)
        headers.append(std::pair<QByteArray, QByteArray>("Connection", "close"));
    const std::optional<ByteRange> range = parseRange(request.headers.value("range"), size);
    qint64 first = 0;
    qint64 length = size;
    int status = 200;
    if (range) {
        if (range->first < 0) {
            headers.append(std::pair<QByteArray, QByteArray>("Content-Range", "bytes */" + QByteArray::number(size)));
            respond(socket, c, request, 416, "text/plain; charset=utf-8", "", headers);
            return;
        }
        first = range->first;
        length = range->last - range->first + 1;
        status = 206;
        headers.append({"Content-Range", "bytes " + QByteArray::number(range->first) + '-'
                                             + QByteArray::number(range->last) + '/'
                                             + QByteArray::number(size)});
    }
    socket->write(responseHead(status, type, length, headers));
    if (request.method == "HEAD" || length == 0) {
        finishResponse(socket, c);
        return;
    }
    file->seek(first);
    c.file = std::move(file);
    c.position = first;
    c.remaining = length;
    c.patches = patches;
    continueFile(socket, c);
}

void OverlayServer::continueFile(QTcpSocket *socket, Connection &c)
{
    while (c.file && socket->bytesToWrite() < kLowWater) {
        QByteArray chunk = c.file->read(std::min(kChunkBytes, c.remaining));
        if (chunk.isEmpty()) {
            // Datei kürzer als erwartet: Verbindung beenden, der Browser fragt neu.
            c.file.reset();
            c.keepAlive = false;
            finishResponse(socket, c);
            return;
        }
        applyPatches(&chunk, c.position, c.patches);
        socket->write(chunk);
        c.position += chunk.size();
        c.remaining -= chunk.size();
        if (c.remaining == 0) {
            c.file.reset();
            c.patches.clear();
            finishResponse(socket, c);
            return;
        }
    }
}

void OverlayServer::handleClock(QTcpSocket *socket, Connection &c, const HttpRequest &request,
                                const QUuid &overlayId)
{
    const Overlay *o = m_store->overlay(overlayId);
    if (request.body.size() > kMaxClockBytes) {
        noteClockRejected(o->address, QStringLiteral("Meldung zu gross"));
        respond(socket, c, request, 413, "text/plain; charset=utf-8", "", kNoStore);
        return;
    }
    ClockReport report;
    QString error;
    bool valid = parseClockReport(request.body, &report, &error);
    if (valid && !report.source.isNull()) {
        // Nur Videoquellen dieses Overlays
        const auto source = std::find_if(o->sources.cbegin(), o->sources.cend(),
                                         [&report](const Source &s) { return s.id == report.source; });
        valid = source != o->sources.cend() && source->kind == SourceKind::Video;
        if (!valid)
            error = QStringLiteral("keine Videoquelle dieses Overlays");
    }
    if (!valid) {
        noteClockRejected(o->address, error);
        respond(socket, c, request, 400, "text/plain; charset=utf-8", "", kNoStore);
        return;
    }
    if (!m_clockLimiter.allow(report.page, c.arrivalNs)) {
        noteClockRejected(o->address, QStringLiteral("zu viele Meldungen der Seite %1").arg(report.page));
        respond(socket, c, request, 429, "text/plain; charset=utf-8", "", kNoStore);
        return;
    }
    report.arrivalNs = c.arrivalNs;
    emit clockReported(overlayId, report);
    respond(socket, c, request, 204, "", "", kNoStore);
}

void OverlayServer::noteClockRejected(const QString &address, const QString &reason)
{
    ++m_clockRejected;
    if (m_clockRejectLog.isValid() && m_clockRejectLog.elapsed() < kClockRejectLogIntervalMs)
        return;
    qWarning("Browserquelle %s: Meldung der Uhr abgewiesen: %s (%d seit der letzten Zeile)",
             qPrintable(browserSourceLogPath(address)), qPrintable(reason), m_clockRejected);
    m_clockRejected = 0;
    m_clockRejectLog.start();
}

void OverlayServer::startEvents(QTcpSocket *socket, Connection &c, const QUuid &overlayId, const QString &page)
{
    const Overlay *o = m_store->overlay(overlayId);
    c.events = true;
    c.overlayId = overlayId;
    c.address = o->address;
    c.token = m_store->token(overlayId);
    c.page = page;
    socket->write(responseHead(200, "text/event-stream; charset=utf-8", -1, kNoStore));
    // Wiederverbinden nach 1 s (EventSource, «retry»)
    socket->write("retry: 1000\n\n");
    sendOverlayEvent(socket, c);
    // P14 d: Laufzustand nur, wenn es einen gibt; die Seite beginnt jede Verbindung ohne (web/overlay.js).
    c.lastLive = QJsonDocument(QJsonObject{{QStringLiteral("elements"), QJsonObject()},
                                           {QStringLiteral("media"), QJsonObject()}})
                     .toJson(QJsonDocument::Compact);
    sendLiveEvent(socket, c);
    sendChatEvent(socket, c); // P16 A5: nur mit Chat-Quelle
    sendHueEvent(socket, c); // P16 B6
    qInfo("Browserquelle verbunden: %s von %s", qPrintable(browserSourceLogPath(c.address)),
          qPrintable(c.peer));
    updateStatus();
    if (!page.isEmpty())
        emit pageOpened(overlayId, page);
}

void OverlayServer::sendGone(QTcpSocket *socket)
{
    socket->write("event: gone\ndata: {}\n\n");
}

void OverlayServer::sendOverlayEvent(QTcpSocket *socket, Connection &c)
{
    const QByteArray data = QJsonDocument(pageData(c.overlayId)).toJson(QJsonDocument::Compact);
    if (data == c.lastData)
        return;
    c.lastData = data;
    socket->write("event: overlay\ndata: " + data + "\n\n");
}

void OverlayServer::sendLiveEvent(QTcpSocket *socket, Connection &c)
{
    const QByteArray data = QJsonDocument(liveData(c.overlayId)).toJson(QJsonDocument::Compact);
    if (data == c.lastLive)
        return;
    c.lastLive = data;
    socket->write("event: live\ndata: " + data + "\n\n");
}

void OverlayServer::sendHueEvent(QTcpSocket *socket, const Connection &c)
{
    const Overlay *o = m_store->overlay(c.overlayId);
    if (!m_hue || !o || !followsColorVote(*o))
        return;
    socket->write("event: hue\ndata: " + QJsonDocument(m_hue()).toJson(QJsonDocument::Compact) + "\n\n");
}

void OverlayServer::hueChanged()
{
    for (auto it = m_connections.cbegin(); it != m_connections.cend(); ++it) {
        if ((*it)->events)
            sendHueEvent(it.key(), **it);
    }
}

void OverlayServer::liveChanged(const QUuid &overlayId)
{
    for (auto it = m_connections.begin(); it != m_connections.end(); ++it) {
        Connection &c = **it;
        if (c.events && c.overlayId == overlayId)
            sendLiveEvent(it.key(), c);
    }
}

void OverlayServer::sendChatEvent(QTcpSocket *socket, const Connection &c)
{
    // Kein Vergleich mit dem letzten Stand: age_ms ist bei jedem Senden anders, und ChatCore meldet
    // nur echte Änderungen
    if (!m_options.chatData)
        return;
    const QJsonObject data = m_options.chatData(c.overlayId);
    if (data.isEmpty())
        return;
    socket->write("event: chat\ndata: " + QJsonDocument(data).toJson(QJsonDocument::Compact) + "\n\n");
}

void OverlayServer::chatChanged(const QUuid &overlayId)
{
    for (auto it = m_connections.begin(); it != m_connections.end(); ++it) {
        const Connection &c = **it;
        if (c.events && c.overlayId == overlayId)
            sendChatEvent(it.key(), c);
    }
}

void OverlayServer::checkStreams(const QUuid &overlayId)
{
    const Overlay *o = m_store->overlay(overlayId);
    const QString token = o ? m_store->token(overlayId) : QString();
    QList<QTcpSocket *> close;
    for (auto it = m_connections.begin(); it != m_connections.end(); ++it) {
        Connection &c = **it;
        if (!c.events || c.overlayId != overlayId)
            continue;
        if (!o || o->address != c.address || token != c.token) {
            // Alte Adresse: Seite lädt neu und bekommt die leere Seite (Teil A 5).
            qInfo("Browserquelle %s: Adresse gilt nicht mehr, Seite wird leer",
                  qPrintable(browserSourceLogPath(c.address)));
            sendGone(it.key());
            c.events = false;
            c.closing = true;
            close.append(it.key());
            continue;
        }
        sendOverlayEvent(it.key(), c);
        sendHueEvent(it.key(), c); // P16 B6: auch für eine neu hinzugefügte Hintergrund-Quelle
                                   // (P17 G2: oder Farbfläche)
    }
    // Erst nach der Schleife: disconnectFromHost kann disconnected() sofort auslösen.
    for (QTcpSocket *socket : std::as_const(close))
        socket->disconnectFromHost();
    updateStatus();
}

void OverlayServer::overlayChanged(const QUuid &overlayId)
{
    checkStreams(overlayId);
}

void OverlayServer::overlayRemoved(const QUuid &overlayId)
{
    checkStreams(overlayId);
}

void OverlayServer::tokenChanged(const QUuid &overlayId)
{
    checkStreams(overlayId);
}

void OverlayServer::allChanged()
{
    QSet<QUuid> ids;
    for (const auto &c : std::as_const(m_connections)) {
        if (c->events)
            ids.insert(c->overlayId);
    }
    for (const QUuid &id : std::as_const(ids))
        checkStreams(id);
}

bool OverlayServer::sendPageEvent(const QUuid &overlayId, const QString &page, const QByteArray &event,
                                  const QJsonObject &data)
{
    if (page.isEmpty())
        return false;
    bool sent = false;
    for (auto it = m_connections.cbegin(); it != m_connections.cend(); ++it) {
        const Connection &c = **it;
        if (!c.events || c.overlayId != overlayId || c.page != page)
            continue;
        it.key()->write("event: " + event + "\ndata: " + QJsonDocument(data).toJson(QJsonDocument::Compact) + "\n\n");
        sent = true;
    }
    return sent;
}

void OverlayServer::heartbeat()
{
    // Kommentarzeile: hält die Verbindung offen und lässt tote Verbindungen auffallen.
    for (auto it = m_connections.cbegin(); it != m_connections.cend(); ++it) {
        if ((*it)->events)
            it.key()->write(": \n\n");
    }
}

void OverlayServer::noteInvalid(const QTcpSocket *socket, const QString &address)
{
    // Im Protokoll und im Fenster nur die lesbare Adresse, nie der Token (Regel 12).
    const QString shown = plausibleAddress(address) ? address : QStringLiteral("?");
    const QString peer = peerText(socket);
    const QString key = peer + QLatin1Char(' ') + shown;
    auto it = m_invalidLogged.find(key);
    if (it == m_invalidLogged.end() || it->elapsed() > kInvalidLogIntervalMs) {
        qWarning("Browserquelle: unbekannte Adresse %s von %s", qPrintable(browserSourceLogPath(shown)),
                 qPrintable(peer));
        QElapsedTimer t;
        t.start();
        m_invalidLogged.insert(key, t);
    }
    m_lastInvalid.start();
    m_lastInvalidText = QStringLiteral("Eine Browserquelle (%1) benutzt eine ungültige Adresse (%2). In OBS "
                                       "die Adresse aus «Kopieren» im Dock «Steuerung» eintragen.")
                            .arg(peer, browserSourceLogPath(shown));
    updateStatus();
}

QString OverlayServer::mediaPath(const QString &reference) const
{
    return m_store->dataDir() + QLatin1Char('/') + reference;
}

int OverlayServer::orientationOf(const QString &reference)
{
    auto it = m_orientations.constFind(reference);
    if (it != m_orientations.constEnd())
        return *it;
    const QString path = mediaPath(reference);
    int orientation = imageFileOrientation(path);
    const QString suffix = QFileInfo(path).suffix().toLower();
    const bool video = contentTypeForSuffix(suffix).startsWith("video/");
    if (video)
        orientation = m_options.videoOrientation ? m_options.videoOrientation(path) : kOrientationNormal;
    m_orientations.insert(reference, orientation);
    return orientation;
}

const BytePatches &OverlayServer::patchesOf(const QString &reference)
{
    auto it = m_patches.find(reference);
    if (it == m_patches.end()) {
        // Ohne Leser für Videos (DSS_MEDIA_SIZE aus) bleibt die Drehung im Video: dann dreht der
        // Browser, wie er will, die Seite dreht nicht (Ausrichtung 1).
        const bool video = contentTypeForSuffix(QFileInfo(reference).suffix()).startsWith("video/");
        it = m_patches.insert(reference, video && !m_options.videoOrientation
                                             ? BytePatches()
                                             : orientationPatches(mediaPath(reference)));
    }
    return *it;
}

QJsonObject OverlayServer::pageData(const QUuid &overlayId)
{
    const Overlay *o = m_store->overlay(overlayId);
    if (!o)
        return {};
    QJsonObject media;
    QJsonObject fonts;
    for (const Source &s : o->sources) {
        if (s.kind == SourceKind::Image || s.kind == SourceKind::Video) {
            if (!media.contains(s.file))
                media.insert(s.file, QJsonObject{{QStringLiteral("orientation"), orientationOf(s.file)}});
            continue;
        }
        // Schriften von Text und Chat (P16 G2: beide Schriften des Chats); Hintergrund hat keine.
        for (const QString &font : sourceMediaReferences(s)) {
            if (fonts.contains(font))
                continue;
            QFile f(mediaPath(font));
            FontLineMetrics m;
            if (f.open(QIODevice::ReadOnly) && fontLineMetrics(f.readAll(), &m))
                fonts.insert(font, QJsonObject{{QStringLiteral("units_per_em"), m.unitsPerEm},
                                               {QStringLiteral("ascent"), m.ascent},
                                               {QStringLiteral("descent"), m.descent},
                                               {QStringLiteral("leading"), m.leading}});
        }
    }
    QJsonObject data{{QStringLiteral("overlay"), overlayToJson(*o)},
                     {QStringLiteral("media"), media},
                     {QStringLiteral("fonts"), fonts}};
    if (hasBackgroundSource(*o)) {
        // P16 B2: Verweise auf die Bilder des Nutzers; null = fehlt oder ungültig (Grundfarbe).
        QJsonObject background;
        for (BackgroundFileKind kind : kBackgroundFileKinds) {
            const QString reference = m_backgroundFiles
                                          ? backgroundFileReference(kind, m_backgroundFiles->info().at(kind))
                                          : QString();
            background.insert(backgroundFileKey(kind),
                              reference.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(reference));
        }
        data.insert(QStringLiteral("background"), background);
    }
    return data;
}

void OverlayServer::setBackgroundFiles(BackgroundFileWatcher *files)
{
    if (m_backgroundFiles)
        disconnect(m_backgroundFiles, nullptr, this, nullptr);
    m_backgroundFiles = files;
    if (!files)
        return;
    connect(files, &BackgroundFileWatcher::changed, this, [this] {
        // Neue Verweise an die Seiten der Overlays mit Hintergrund-Quelle
        QSet<QUuid> ids;
        for (const auto &c : std::as_const(m_connections)) {
            const Overlay *o = c->events ? m_store->overlay(c->overlayId) : nullptr;
            if (o && hasBackgroundSource(*o))
                ids.insert(c->overlayId);
        }
        for (const QUuid &id : std::as_const(ids))
            checkStreams(id);
    });
}

QJsonObject OverlayServer::liveData(const QUuid &overlayId)
{
    QJsonObject elements;
    QJsonObject media;
    if (m_live && m_store->overlay(overlayId)) {
        const LiveElements live = m_live->elements(overlayId);
        for (auto it = live.cbegin(); it != live.cend(); ++it) {
            QJsonObject e;
            e.insert(QStringLiteral("visible"), it->visible ? QJsonValue(*it->visible) : QJsonValue(QJsonValue::Null));
            e.insert(QStringLiteral("text"), it->text ? QJsonValue(*it->text) : QJsonValue(QJsonValue::Null));
            if (it->image.isEmpty()) {
                e.insert(QStringLiteral("image"), QJsonValue(QJsonValue::Null));
            } else {
                const QString path = livePagePath(it->image);
                e.insert(QStringLiteral("image"), path);
                media.insert(path, QJsonObject{{QStringLiteral("orientation"), orientationOf(it->image)}});
            }
            elements.insert(it.key().toString(QUuid::WithoutBraces), e);
        }
    }
    return {{QStringLiteral("elements"), elements}, {QStringLiteral("media"), media}};
}

} // namespace dss
