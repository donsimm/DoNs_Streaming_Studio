#include "coreservice.h"

#include "actionprotocol.h"
#include "actionservice.h"
#include "browsersource.h"
#include "chatcore.h" // P16 A5
#include "cameraprotocol.h"
#include "chatbotoverlay.h"
#include "eventtypes.h"
#include "obsconnection.h"
#include "obsevents.h"
#include "obssecretstore.h"
#include "obssources.h"
#include "overlaylivestate.h"
#include "version.h"
#if DSS_CORE_OVERLAY_SERVER
#include "overlayserver.h"
#endif
#if DSS_CORE_AUDIO
#include "actionsound.h"
#include "audiooutput.h"
#include "mixer.h"
#endif
#if DSS_CORE_AUDIO && DSS_CORE_OVERLAY_SERVER
#include "videoaudio.h"
#endif
#if DSS_CORE_TWITCH
#include "eventsubconnection.h"
#include "twitchservice.h"
#endif
#if DSS_CORE_CAMERA
#include "cameraserviceclient.h"
#endif

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QDateTime>
#include <QTimer>

namespace {

constexpr int kStatsIntervalMs = 1000; // Leistungswerte einmal pro Sekunde (Teil E)
constexpr int kProbeTimeoutMs = 500;   // Prüfen, ob unter dem Pfad schon ein Kern antwortet
constexpr qsizetype kMaxSocketPathBytes = 107;
// Übernehmen (P10-vor, Punkt 67): höchstens zwei Dateien gleichzeitig. Eine kleine Datei wartet
// so nicht hinter einer grossen; mehr Threads teilen sich nur dieselbe Platte.
constexpr int kImportThreads = 2;
// Stand der Übernahmen (P10b, Punkt 73) höchstens alle 200 ms an die Fenster
constexpr int kProgressIntervalMs = 200;

} // namespace

CoreService::CoreService(dss::OverlayStore *store, const QString &socketPath,
                         dss::CoreSettingsStore *settings, QObject *parent)
    : QObject(parent)
    , m_store(store)
    , m_socketPath(socketPath)
    , m_settings(settings)
    , m_server(new QLocalServer(this))
    , m_statsTimer(new QTimer(this))
    , m_saver(new dss::SaveScheduler(this))
    , m_fontLoader(new dss::FontCatalogLoader(this))
{
    // Änderungen gelten sofort im Speicher, die Dateien schreibt m_saver zusammengefasst (Teil A).
    m_store->setDeferredWrites(true);
    connect(m_saver, &dss::SaveScheduler::saveRequested, this, &CoreService::onSaveRequested);
    connect(m_fontLoader, &dss::FontCatalogLoader::finished, this, &CoreService::onFontsLoaded);
#if DSS_CORE_IMPORT_THREAD
    // Kopie und SHA-256 neuer Dateien in eigenen Threads (P10-vor, Punkt 67); Overlays und
    // liste.json ändert der Kern weiterhin nur hier in der Hauptschleife (onImportFinished).
    m_importer = new dss::MediaImporter(m_store->mediaDir(), kImportThreads, this);
    connect(m_importer, &dss::MediaImporter::finished, this, &CoreService::onImportFinished);
#endif
    // Namen und Ordner der Medien schreibt nur der Kern (P10b, Teil A 1).
    m_store->setWritesMediaLibrary(true);
    // P14 d: Laufzustand der Overlays, Profilbilder unter <Datenordner>/live-bilder
    dss::OverlayLiveState::Options liveOptions;
    liveOptions.imageDir = m_store->dataDir() + QLatin1Char('/') + QLatin1String(dss::kLiveImageDir);
    m_live = new dss::OverlayLiveState(m_store, liveOptions, this);
    connect(m_live, &dss::OverlayLiveState::changed, this, &CoreService::onLiveChanged);
    m_progressTimer = new QTimer(this);
    m_progressTimer->setInterval(kProgressIntervalMs);
    connect(m_progressTimer, &QTimer::timeout, this, &CoreService::broadcastImportProgress);
    m_lastProgress = dss::importProgressMessage({});
    m_lastMediaList = dss::mediaListMessage(mediaListData());
    if (m_settings) {
        // Punkt 85: leere Adresse im Heimnetz ohne Neustart eintragen, sobald es eine
        // Standardroute gibt; der Server hört dann auch dort zu (settingsApplied).
        m_addressWatcher = new dss::HomeAddressWatcher(m_settings,
                                                       dss::HomeAddressWatcher::kIntervalMs, this);
        connect(m_addressWatcher, &dss::HomeAddressWatcher::filled, this, [this](const QString &line) {
            qInfo("%s", qPrintable(line));
            settingsApplied();
        });
    }
    // Ohne Verbindung (Twitch, YouTube, NDI; OBS bis setObsConnection): «nicht eingerichtet» (grau).
    for (dss::Connection c : dss::kAllConnections)
        m_connectionStates.insert(c, dss::ConnectionState::Off);
    connect(m_server, &QLocalServer::newConnection, this, &CoreService::onNewConnection);
    m_statsTimer->setInterval(kStatsIntervalMs);
    connect(m_statsTimer, &QTimer::timeout, this, &CoreService::sampleStats);
    // P13: Ereignisfluss. Der Kern hört auf alle Typen und schickt jedem Fenster, was es bestellt hat.
    m_events = new dss::events::EventBus(this);
    m_windowEvents = m_events->subscribe(this, dss::events::eventTypeNames(),
                                         [this](const dss::events::Event &event) { onEvent(event); });
    setupBackgroundFiles(); // P16 B2 (colorcore.cpp)
}

CoreService::~CoreService()
{
    stopImports();
    QString error;
    if (!savePending(&error))
        qCritical("Nicht gespeichert: %s", qPrintable(error));
    const QList<QLocalSocket *> sockets = m_clients.keys();
    m_clients.clear();
    for (QLocalSocket *socket : sockets) {
        socket->disconnect(this);
        socket->abort();
    }
    m_server->close(); // entfernt die Socket-Datei
}

CoreService::ListenResult CoreService::listen(QString *error)
{
    // sun_path in sockaddr_un fasst 108 Byte einschliesslich der abschliessenden Null (unix(7),
    // https://man7.org/linux/man-pages/man7/unix.7.html); Qt meldet sonst nur «Name error».
    if (QFile::encodeName(m_socketPath).size() > kMaxSocketPathBytes) {
        *error = QStringLiteral("Pfad der Verbindung zu lang (%1 Byte, höchstens %2): %3")
                     .arg(QFile::encodeName(m_socketPath).size()).arg(kMaxSocketPathBytes)
                     .arg(m_socketPath);
        return ListenResult::Failed;
    }
    const QString dir = QFileInfo(m_socketPath).absolutePath();
    if (!QDir().mkpath(dir)
        || !QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) {
        *error = QStringLiteral("Ordner %1 kann nicht angelegt werden").arg(dir);
        return ListenResult::Failed;
    }
    // Eine übrig gebliebene Socket-Datei (Absturz) lässt listen() scheitern und wird
    // entfernt, aber nur, wenn dort kein Kern mehr antwortet.
    // https://doc.qt.io/qt-6.8/qlocalserver.html#removeServer
    if (QFileInfo::exists(m_socketPath)) {
        QLocalSocket probe;
        probe.connectToServer(m_socketPath);
        if (probe.waitForConnected(kProbeTimeoutMs)) {
            probe.abort();
            *error = QStringLiteral("Unter %1 antwortet schon ein Kern").arg(m_socketPath);
            return ListenResult::InUse;
        }
        QLocalServer::removeServer(m_socketPath);
    }
    // Nur der Benutzer darf sich verbinden.
    // https://doc.qt.io/qt-6.8/qlocalserver.html#SocketOption-enum
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server->listen(m_socketPath)) {
        *error = QStringLiteral("Verbindung %1 kann nicht geöffnet werden (%2)")
                     .arg(m_socketPath, m_server->errorString());
        return ListenResult::Failed;
    }
    qInfo("Verbindung offen: %s", qPrintable(m_server->fullServerName()));
    // P14 d: Profilbilder der letzten Sitzung weg (Laufzustand beginnt leer)
    if (const int removed = m_live->clearImages(); removed > 0)
        qInfo("Laufzustand: %d alte Profilbilder gelöscht", removed);
    m_sinceLastSample.start();
    sampleStats();
    m_statsTimer->start();
    return ListenResult::Ok;
}

QList<dss::OverlaySummary> CoreService::summaries() const
{
    QList<dss::OverlaySummary> list;
    for (const dss::Overlay &o : m_store->overlays())
        list.append(dss::summarizeOverlay(o));
    return list;
}

QJsonObject CoreService::listMessage() const
{
    return dss::overlayListMessage(m_store->layout(), summaries(), m_store->layoutError());
}

int CoreService::stopImports()
{
    if (!m_importer || m_imports.isEmpty())
        return 0;
    const int count = m_importer->cancelAll();
    for (const PendingImport &p : std::as_const(m_imports))
        qWarning("Übernehmen abgebrochen: %s", qPrintable(p.file));
    m_imports.clear();
    m_progressTimer->stop();
    removeCanceledCopies();
    return count;
}

bool CoreService::savePending(QString *error)
{
    // P14 b3: Variablen und Zuschauer des Aktionssystems
    if (m_actions && !m_actions->savePending(error))
        return false;
    if (!saveColorVote(error)) // P16 B6 (colorcore.cpp)
        return false;
    if (!m_store->hasPendingWrites())
        return true;
    return m_store->flushPendingWrites(error);
}

void CoreService::setActionService(ActionService *actions)
{
    m_actions = actions;
    connect(actions, &ActionService::broadcastRequested, this, &CoreService::broadcast);
}

void CoreService::handleActionsRequest(QLocalSocket *socket, const QJsonObject &message)
{
    if (!m_actions) {
        send(socket, dss::changeResultMessage({std::max<qint64>(dss::messageRequestId(message), 0), false, QUuid(),
                                               QString::fromLatin1(dss::err::kActionsUnavailable),
                                               QStringLiteral("Aktionssystem nicht gebaut (DSS_CORE_ACTIONS aus)")}));
        return;
    }
    QPointer<QLocalSocket> target(socket);
    m_actions->handleRequest(message, [this, target](const QJsonObject &reply) {
        if (target)
            send(target, reply);
    });
}

void CoreService::onSaveRequested()
{
    QString error;
    if (savePending(&error))
        return;
    // Bleibt vorgemerkt; der nächste Versuch kommt mit der nächsten Änderung und beim Beenden.
    qCritical("Speichern fehlgeschlagen: %s", qPrintable(error));
    broadcast(dss::errorMessage({QString::fromLatin1(dss::err::kSaveFailed),
                                 QStringLiteral("Speichern fehlgeschlagen: ") + error, QString()}));
}

std::pair<int, int> CoreService::broadcastDifferences(const QList<dss::Overlay> &before,
                                                      const QJsonObject &listBefore)
{
    int changed = 0;
    int removed = 0;
    for (const dss::Overlay &o : m_store->overlays()) {
        const auto old = std::find_if(before.begin(), before.end(),
                                      [&o](const dss::Overlay &b) { return b.id == o.id; });
        if (old == before.end() || !(*old == o)) {
            broadcast(dss::overlayMessage(dss::msg::kOverlayChanged, o, m_store->mediaSizes(o)));
#if DSS_CORE_OVERLAY_SERVER
            // Auch an die Seiten der Browserquelle (K-02: das ganze Overlay)
            if (m_overlayServer)
                m_overlayServer->overlayChanged(o.id);
#endif
            ++changed;
        }
    }
    for (const dss::Overlay &b : before) {
        if (!m_store->overlay(b.id)) {
            broadcast(dss::overlayIdMessage(dss::msg::kOverlayRemoved, b.id));
#if DSS_CORE_OVERLAY_SERVER
            if (m_overlayServer)
                m_overlayServer->overlayRemoved(b.id);
#endif
            ++removed;
        }
    }
    const QJsonObject listAfter = listMessage();
    if (listAfter != listBefore)
        broadcast(listAfter);
    // P14 d: Laufzustand gelöschter Overlays und Quellen fällt weg
    if (changed > 0 || removed > 0)
        m_live->overlaysChanged();
    if (m_chat && (changed > 0 || removed > 0))
        m_chat->overlaysChanged(); // P16 A5: Kasten, Schrift, Quelle neu oder gelöscht
#if DSS_CORE_AUDIO && DSS_CORE_OVERLAY_SERVER
    // P12b b4: Stopp-Regeln (Ausgabe aus, Quelle verborgen, gelöscht oder geändert)
    if (m_videoAudio && (changed > 0 || removed > 0))
        m_videoAudio->overlaysChanged();
#endif
    return {changed, removed};
}

void CoreService::reload()
{
    // Zuerst speichern, was noch offen ist, sonst ginge es beim Neu laden verloren.
    QString error;
    if (!savePending(&error))
        qCritical("Vor dem Neu laden nicht gespeichert: %s", qPrintable(error));
    const QList<dss::Overlay> before = m_store->overlays();
    const QJsonObject listBefore = listMessage();
    if (!m_store->load(&error)) {
        qCritical("Neu laden fehlgeschlagen: %s", qPrintable(error));
        return;
    }
    for (const QString &e : m_store->loadErrors())
        qWarning("Fehler beim Laden: %s", qPrintable(e));
    for (const QString &w : m_store->loadWarnings())
        qWarning("Warnung: %s", qPrintable(w));

    const auto [changed, removed] = broadcastDifferences(before, listBefore);
    broadcastMediaListIfChanged();
    updateBrowserSources();
    updateObsSources();
#if DSS_CORE_OVERLAY_SERVER
    // Token können sich beim Neu laden geändert haben (tokens.json von Hand).
    if (m_overlayServer)
        m_overlayServer->allChanged();
#endif
    qInfo("Neu geladen: %lld Overlays, %d geändert oder neu, %d entfernt",
          static_cast<long long>(m_store->overlays().size()), changed, removed);
    if (m_actions)
        m_actions->load(); // P14 b3: aktionen.json und die Dateien der Zuschauer
    // Schriftdateien im Datenordner können sich geändert haben.
    if (m_fontsLoaded) {
        m_fontsLoaded = false;
        m_broadcastFonts = true;
        startFontLoading();
    }
}

void CoreService::createChatBotOverlay()
{
    const QList<dss::Overlay> before = m_store->overlays();
    const QJsonObject listBefore = listMessage();
    QString error;
    QString warning;
    switch (dss::ensureChatBotOverlay(m_store, &error, &warning)) {
    case dss::ChatBotOverlayResult::Exists:
        qInfo("Overlay «Chat-Bot» gibt es schon, nicht angelegt");
        return;
    case dss::ChatBotOverlayResult::Failed:
        qCritical("Overlay «Chat-Bot» nicht angelegt: %s", qPrintable(error));
        break; // Schrift oder Bild können schon in der Mediathek sein
    case dss::ChatBotOverlayResult::Created:
        qInfo("Overlay «Chat-Bot» angelegt");
        if (!warning.isEmpty())
            qWarning("%s", qPrintable(warning));
        break;
    }
    broadcastDifferences(before, listBefore);
    broadcastMediaListIfChanged();
    updateBrowserSources();
    updateObsSources();
}

void CoreService::onNewConnection()
{
    while (QLocalSocket *socket = m_server->nextPendingConnection()) {
        m_clients.insert(socket, Client());
        connect(socket, &QLocalSocket::readyRead, this, [this, socket] { onReadyRead(socket); });
        connect(socket, &QLocalSocket::disconnected, this, [this, socket] { onDisconnected(socket); });
        connect(socket, &QLocalSocket::bytesWritten, this, [this, socket] { reportDroppedEvents(socket); });
        // Der Kern grüsst zuerst (docs/08-kern-schnittstelle.md, «Ablauf»).
        // Datenordner im hello (P09): Das Fenster liest Bilder, Videos und Schriften von dort.
        send(socket, dss::helloMessage({QStringLiteral("dss-core"), dss::version(),
                                        dss::kProtocolVersion,
                                        QFileInfo(m_store->dataDir()).absoluteFilePath()}));
    }
}

void CoreService::onDisconnected(QLocalSocket *socket)
{
    m_fontWaiters.removeAll(QPointer<QLocalSocket>(socket));
    const auto it = m_clients.find(socket);
    if (it != m_clients.end()) {
        if (it->greeted)
            qInfo("Verbindung getrennt: %s (noch %lld)", qPrintable(it->hello.program),
                  static_cast<long long>(m_clients.size() - 1));
        m_clients.erase(it);
    }
    socket->deleteLater();
}

void CoreService::onReadyRead(QLocalSocket *socket)
{
    auto it = m_clients.find(socket);
    if (it == m_clients.end())
        return;
    it->lines.append(socket->readAll());
    QByteArray line;
    for (;;) {
        it = m_clients.find(socket);
        if (it == m_clients.end())
            return;
        const dss::LineSplitter::Result r = it->lines.next(&line);
        if (r == dss::LineSplitter::Result::None)
            return;
        if (r == dss::LineSplitter::Result::TooLong) {
            sendError(socket, dss::err::kMessageTooLong,
                      QStringLiteral("Nachricht länger als %1 Byte, Verbindung wird getrennt")
                          .arg(dss::kMaxMessageBytes),
                      QString());
            socket->disconnectFromServer();
            return;
        }
        QJsonObject message;
        QString error;
        if (!dss::decodeMessage(line, &message, &error)) {
            sendError(socket, dss::err::kInvalidJson, error, QString());
            continue;
        }
        handleMessage(socket, *it, message);
    }
}

void CoreService::handleMessage(QLocalSocket *socket, Client &client, const QJsonObject &message)
{
    const QString type = dss::messageType(message);
    QString error;
    if (type == QLatin1String(dss::msg::kHello)) {
        dss::Hello hello;
        if (!dss::parseHello(message, &hello, &error)) {
            sendError(socket, dss::err::kInvalidMessage, error, type);
            return;
        }
        if (hello.protocolVersion != dss::kProtocolVersion) {
            sendError(socket, dss::err::kProtocolVersion,
                      QStringLiteral("Schnittstelle Version %1 erwartet, erhalten %2")
                          .arg(dss::kProtocolVersion).arg(hello.protocolVersion),
                      type);
            socket->disconnectFromServer();
            return;
        }
        client.greeted = true;
        client.hello = hello;
        qInfo("Verbunden: %s %s (%lld Verbindungen)", qPrintable(hello.program),
              qPrintable(hello.version), static_cast<long long>(m_clients.size()));
        send(socket, listMessage());
        // Medienliste (P10b); hat sie sich seit der letzten geändert, an alle.
        if (const QJsonObject media = dss::mediaListMessage(mediaListData());
            media != m_lastMediaList) {
            m_lastMediaList = media;
            broadcast(media);
        } else {
            send(socket, media);
        }
        if (!m_imports.isEmpty())
            send(socket, m_lastProgress);
        send(socket, dss::connectionsMessage(m_connectionStates));
        send(socket, serverStatusMessage());
        send(socket, obsStatusMessage());
        send(socket, obsSourcesMessage());
        send(socket, twitchStatusMessage());
        send(socket, youtubeStatusMessage()); // P16 A12
        send(socket, audioOutputsMessage());
        send(socket, cameraServiceMessage()); // P15 d2
        send(socket, backgroundFilesMessage()); // P16 B2 (colorcore.cpp)
        send(socket, colorVoteMessage());       // P16 B6 (colorcore.cpp)
        send(socket, dss::overlayLiveMessage(m_live->all())); // P14 d
        send(socket, overlayChatMessage());                   // P16 A5
        // P14 b3: Aktionssystem (actions_config, actions_status)
        if (m_actions) {
            for (const QJsonObject &m : m_actions->helloMessages())
                send(socket, m);
        } else {
            send(socket, dss::actionsStatusMessage({QStringLiteral("unavailable"),
                                                    QStringLiteral("Aktionssystem nicht gebaut"), 0, {}, {}}));
        }
        if (m_lastStats)
            send(socket, dss::statsMessage(*m_lastStats));
        return;
    }
    if (!client.greeted) {
        sendError(socket, dss::err::kHelloMissing,
                  QStringLiteral("Zuerst hello schicken"), type);
        return;
    }
    if (dss::isChangeType(type)) {
        handleChange(socket, message);
    } else if (type == QLatin1String(dss::msg::kGetFonts)) {
        handleGetFonts(socket);
    } else if (type == QLatin1String(dss::msg::kGetSettings) && m_settings) {
        send(socket, settingsMessage());
    } else if (type == QLatin1String(dss::msg::kUpdateSettings) && m_settings) {
        handleSettingsUpdate(socket, message);
    } else if (type == QLatin1String(dss::msg::kResetSettings) && m_settings) {
        handleSettingsReset(socket, message);
    } else if (type == QLatin1String(dss::msg::kObsCreateSource)) {
        handleObsSourceRequest(socket, message, true);
    } else if (type == QLatin1String(dss::msg::kObsAddToScene)) {
        handleObsSourceRequest(socket, message, false);
    } else if (type == QLatin1String(dss::msg::kOverlayLiveSet)) {
        handleLiveRequest(socket, message, false);
    } else if (type == QLatin1String(dss::msg::kOverlayLiveReset)) {
        handleLiveRequest(socket, message, true);
    } else if (type == QLatin1String(dss::msg::kGetBrowserSource)) {
        QUuid id;
        if (!dss::parseGetBrowserSource(message, &id, &error)) {
            sendError(socket, dss::err::kInvalidMessage, error, type);
            return;
        }
        client.browserSource = id;
        client.browserSourceSent = {};
        updateBrowserSources();
    } else if (type == QLatin1String(dss::msg::kSubscribeEvents)) {
        handleSubscribeEvents(socket, client, message);
    } else if (dss::isActionsRequestType(type)) {
        handleActionsRequest(socket, message);
    } else if (type == QLatin1String(dss::msg::kCameraCall)) {
        handleCameraCall(socket, message);
    } else if (type == QLatin1String(dss::msg::kColorVoteReset) || type == QLatin1String(dss::msg::kColorRewardsCreate)) {
        handleColorVoteRequest(socket, message); // P16 B6 (colorcore.cpp)
    } else if (type == QLatin1String(dss::msg::kTwitchLoginStart) || type == QLatin1String(dss::msg::kTwitchLoginCancel)
               || type == QLatin1String(dss::msg::kTwitchLogout)) {
        handleTwitchRequest(socket, message);
    } else if (type == QLatin1String(dss::msg::kYouTubeLoginStart) || type == QLatin1String(dss::msg::kYouTubeLoginCancel)
               || type == QLatin1String(dss::msg::kYouTubeLogout)) {
        handleYouTubeRequest(socket, message); // P16 A12
    } else if (type == QLatin1String(dss::msg::kGetOverlayList)) {
        send(socket, listMessage());
    } else if (type == QLatin1String(dss::msg::kGetMediaList)) {
        send(socket, dss::mediaListMessage(mediaListData()));
    } else if (type == QLatin1String(dss::msg::kGetOverlay)) {
        QUuid id;
        if (!dss::parseOverlayId(message, &id, &error)) {
            sendError(socket, dss::err::kInvalidMessage, error, type);
            return;
        }
        const dss::Overlay *o = m_store->overlay(id);
        if (!o) {
            sendError(socket, dss::err::kUnknownOverlay,
                      QStringLiteral("Kein Overlay mit der Kennung %1")
                          .arg(id.toString(QUuid::WithoutBraces)),
                      type);
            return;
        }
        send(socket, dss::overlayMessage(dss::msg::kOverlay, *o, m_store->mediaSizes(*o)));
    } else if (type == QLatin1String(dss::msg::kQuitRequest)) {
        int otherWindows = 0;
        for (auto it = m_clients.cbegin(); it != m_clients.cend(); ++it) {
            if (it.key() != socket && it->greeted
                && it->hello.program == QLatin1String(kWindowProgram))
                ++otherWindows;
        }
        const dss::QuitReply reply{otherWindows == 0, otherWindows};
        send(socket, dss::quitReplyMessage(reply));
        socket->flush();
        if (reply.accepted) {
            qInfo("Beenden erbeten von %s, kein anderes Fenster verbunden: beende",
                  qPrintable(client.hello.program));
            QTimer::singleShot(0, this, &CoreService::quitRequested);
        } else {
            qInfo("Beenden erbeten von %s, abgelehnt: %d andere Fenster verbunden",
                  qPrintable(client.hello.program), otherWindows);
        }
    } else {
        sendError(socket, dss::err::kUnknownType,
                  QStringLiteral("Unbekannte Nachricht «%1»").arg(type), type);
    }
}

dss::BrowserSourceInfo CoreService::browserSourceInfo(const QUuid &overlayId) const
{
    dss::BrowserSourceInfo info{overlayId, QString(), QString()};
    const dss::Overlay *o = m_store->overlay(overlayId);
    const QString token = m_store->token(overlayId);
    if (!o)
        info.problem = QStringLiteral("Kein Overlay mit dieser Kennung.");
    else if (token.isEmpty())
        info.problem = QStringLiteral("Das Overlay hat keinen Token. «Neuer Token» erzeugt einen.");
    else if (!m_settings)
        info.problem = QStringLiteral("Der Kern hat keine Einstellungen.");
    else if (m_settings->settings().homeAddress.isEmpty())
        info.problem = QStringLiteral("Keine Adresse im Heimnetz eingestellt (Dialog «Einstellungen»).");
    else
        info.url = dss::browserSourceUrl(m_settings->settings().homeAddress, m_settings->settings().port,
                                         o->address, token);
    return info;
}

void CoreService::updateBrowserSources()
{
    for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
        if (!it->greeted || it->browserSource.isNull())
            continue;
        const dss::BrowserSourceInfo info = browserSourceInfo(it->browserSource);
        if (info == it->browserSourceSent)
            continue;
        it->browserSourceSent = info;
        send(it.key(), dss::browserSourceMessage(info));
    }
}

void CoreService::setOverlayServer(dss::OverlayServer *server)
{
#if DSS_CORE_OVERLAY_SERVER
    m_overlayServer = server;
    server->setLiveState(m_live); // P14 d
    connectBackgroundFiles();     // P16 B2 (colorcore.cpp)
    connect(server, &dss::OverlayServer::statusChanged, this,
            [this] { broadcast(serverStatusMessage()); });
    connect(server, &dss::OverlayServer::pageOpened, this, &CoreService::onPageOpened);
    connectVideoAudio();
    const dss::CoreSettings s = m_settings ? m_settings->settings() : dss::defaultCoreSettings();
    server->configure(s.port, s.homeAddress);
    broadcast(serverStatusMessage());
#else
    Q_UNUSED(server);
#endif
}

void CoreService::onPageOpened(const QUuid &overlayId, const QString &page)
{
#if DSS_CORE_OVERLAY_SERVER
    // P12b, Rückfall nach M3: Beim Laden einer schon aktiven Quelle meldet OBS der Seite kein
    // «aktiv». Der Kern fragt OBS und schickt der Seite «obs_active»; sie übernimmt es nur, solange
    // ihr Zustand unbekannt ist (web/overlay.js). Ohne Antwort kein Ereignis, Verhalten wie zuvor.
    const dss::Overlay *o = m_store->overlay(overlayId);
    const QString label = QStringLiteral("Seite %1 von «%2»").arg(page, o ? o->name : QStringLiteral("?"));
    if (!m_obsSources) {
        qInfo("OBS: %s: Zustand im Programm unbekannt (OBS nicht eingerichtet), kein obs_active", qPrintable(label));
        return;
    }
    const QPointer<dss::OverlayServer> server(m_overlayServer);
    m_obsSources->queryActive(overlayId, [server, overlayId, page, label](const dss::obs::ObsSources::ActiveResult &r) {
        if (!server)
            return;
        if (!r.active.has_value()) {
            qInfo("OBS: %s: Zustand im Programm unbekannt (%s), kein obs_active", qPrintable(label),
                  qPrintable(r.detail));
            return;
        }
        const bool active = *r.active;
        const bool sent = server->sendPageEvent(overlayId, page, "obs_active",
                                                QJsonObject{{QStringLiteral("active"), active}});
        qInfo("OBS: %s: Quelle %s (%d Quellen gefragt), obs_active %s", qPrintable(label),
              active ? "im Programm" : "nicht im Programm", r.sources,
              sent ? "geschickt" : "nicht geschickt (Seite getrennt)");
    });
#else
    Q_UNUSED(overlayId);
    Q_UNUSED(page);
#endif
}

void CoreService::handleLiveRequest(QLocalSocket *socket, const QJsonObject &message, bool reset)
{
    const QString type = dss::messageType(message);
    QString error;
    const QPointer<QLocalSocket> target(socket);
    const auto answer = [this, target](const dss::ChangeResult &result) {
        if (target && m_clients.contains(target))
            send(target, dss::changeResultMessage(result));
    };
    if (reset) {
        dss::LiveResetRequest r;
        if (!dss::parseLiveReset(message, &r, &error)) {
            sendError(socket, dss::err::kInvalidMessage, error, type);
            return;
        }
        error = m_live->reset(r);
        answer({r.requestId, error.isEmpty(), QUuid(),
                error.isEmpty() ? QString() : QString::fromLatin1(dss::err::kUnknownOverlay), error});
        return;
    }
    dss::LiveSetRequest r;
    if (!dss::parseLiveSet(message, &r, &error)) {
        sendError(socket, dss::err::kInvalidMessage, error, type);
        return;
    }
    const qint64 requestId = r.requestId;
    m_live->set(r, [answer, requestId](const dss::OverlayLiveState::Result &result) {
        answer({requestId, result.ok, QUuid(), result.code, result.message, result.warning});
    });
}

void CoreService::onLiveChanged(const QUuid &overlayId)
{
    broadcast(dss::overlayLiveMessage(m_live->all()));
#if DSS_CORE_OVERLAY_SERVER
    if (m_overlayServer)
        m_overlayServer->liveChanged(overlayId);
#else
    Q_UNUSED(overlayId);
#endif
}

QJsonObject CoreService::serverStatusMessage() const
{
    dss::ServerStatusInfo info;
#if DSS_CORE_OVERLAY_SERVER
    if (m_overlayServer) {
        const dss::OverlayServer::Status s = m_overlayServer->status();
        info.enabled = true;
        info.listening = s.listening;
        info.problems = s.problems;
        info.invalidUse = s.invalidUse;
        info.pages = s.pages;
    }
#endif
    return dss::serverStatusMessage(info);
}

void CoreService::setObsConnection(dss::obs::ObsConnection *connection, dss::obs::ObsSecretStore *secrets,
                                   dss::obs::ObsSources *sources)
{
    using dss::obs::ObsConnection;
    using dss::obs::ObsSources;
    m_obs = connection;
    m_obsSecrets = secrets;
    m_obsSources = sources;
    connect(connection, &ObsConnection::stateChanged, this, &CoreService::onObsChanged);
    connect(connection, &ObsConnection::currentSceneChanged, this, &CoreService::onObsChanged);
    connect(sources, &ObsSources::scenesChanged, this, &CoreService::onObsChanged);
    connect(sources, &ObsSources::entriesChanged, this, [this] { broadcast(obsSourcesMessage()); });
    new ObsEvents(connection, m_events, this); // P13: obs.scene_changed auf dem Ereignisfluss
    // Zuerst der Sollzustand: Der Abgleich beim Verbinden braucht ihn.
    updateObsSources();
    applyObsSettings();
}

void CoreService::updateObsSources()
{
    if (!m_obsSources)
        return;
    QList<dss::obs::ObsSources::Desired> desired;
    for (const dss::Overlay &o : m_store->overlays())
        desired.append({o.id, browserSourceInfo(o.id).url, o.width, o.height});
    m_obsSources->setDesired(desired);
}

QJsonObject CoreService::obsSourcesMessage() const
{
    using Source = dss::obs::ObsSources;
    QList<dss::ObsSourceInfo> sources;
    if (m_obsSources) {
        const QList<Source::Entry> entries = m_obsSources->entries();
        for (const Source::Entry &e : entries) {
            const dss::ObsSourceState state = e.state == Source::SourceState::Present   ? dss::ObsSourceState::Present
                                              : e.state == Source::SourceState::Missing ? dss::ObsSourceState::Missing
                                                                                        : dss::ObsSourceState::None;
            sources.append({e.overlayId, state, e.inputName});
        }
    }
    return dss::obsSourcesMessage(sources);
}

void CoreService::handleObsSourceRequest(QLocalSocket *socket, const QJsonObject &message, bool create)
{
    using Source = dss::obs::ObsSources;
    dss::ObsSourceRequest request;
    QString error;
    const bool parsed = create ? dss::parseObsCreateSource(message, &request, &error)
                               : dss::parseObsAddToScene(message, &request, &error);
    if (!parsed) {
        sendError(socket, dss::err::kInvalidMessage, error, dss::messageType(message));
        return;
    }
    if (!m_store->overlay(request.overlayId)) {
        send(socket, dss::changeResultMessage({request.requestId, false, QUuid(),
                                               QString::fromLatin1(dss::err::kUnknownOverlay),
                                               QStringLiteral("Kein Overlay mit dieser Kennung.")}));
        return;
    }
    if (!m_obsSources) {
        send(socket, dss::changeResultMessage({request.requestId, false, QUuid(),
                                               QString::fromLatin1(dss::err::kObsNotConnected),
                                               QStringLiteral("OBS ist nicht verbunden.")}));
        return;
    }
    const dss::BrowserSourceInfo info = browserSourceInfo(request.overlayId);
    if (create && info.url.isEmpty()) {
        send(socket, dss::changeResultMessage({request.requestId, false, QUuid(),
                                               QString::fromLatin1(dss::err::kRejected), info.problem}));
        return;
    }
    const qint64 requestId = request.requestId;
    const QPointer<QLocalSocket> target(socket);
    const auto done = [this, target, requestId](const Source::Result &result) {
        if (!result.message.isEmpty())
            qWarning("OBS: %s", qPrintable(result.message));
        if (!target || !m_clients.contains(target.data()))
            return;
        const char *code = dss::err::kRejected;
        switch (result.failure) {
        case Source::Failure::None:
            send(target.data(), dss::changeResultMessage({requestId, true, QUuid(), QString(), QString()}));
            return;
        case Source::Failure::NotConnected:
            code = dss::err::kObsNotConnected;
            break;
        case Source::Failure::NameTaken:
            code = dss::err::kObsNameTaken;
            break;
        case Source::Failure::SourceMissing:
            code = dss::err::kObsSourceMissing;
            break;
        case Source::Failure::Timeout:
            code = dss::err::kObsTimeout;
            break;
        case Source::Failure::SceneMissing:
        case Source::Failure::Rejected:
            break;
        }
        send(target.data(), dss::changeResultMessage({requestId, false, QUuid(), QString::fromLatin1(code),
                                                      result.message}));
    };
    if (create)
        m_obsSources->createSource(request.overlayId, request.sceneUuid, request.name, done);
    else
        m_obsSources->addToScene(request.overlayId, request.sceneUuid, done);
}

void CoreService::applyObsSettings(bool passwordChanged)
{
    if (!m_obs || !m_settings)
        return;
    const dss::CoreSettings s = m_settings->settings();
    m_obs->configure({s.obsEnabled, s.obsHost, s.obsPort}, passwordChanged);
}

void CoreService::onObsChanged()
{
    using State = dss::obs::ObsConnection::State;
    const State state = m_obs->state();
    const dss::ConnectionState shown = state == State::Connected    ? dss::ConnectionState::Connected
                                       : state == State::Connecting ? dss::ConnectionState::Connecting
                                       : state == State::Error      ? dss::ConnectionState::Error
                                                                    : dss::ConnectionState::Off;
    if (m_connectionStates.value(dss::Connection::Obs) != shown) {
        m_connectionStates.insert(dss::Connection::Obs, shown);
        broadcast(dss::connectionsMessage(m_connectionStates));
    }
    broadcast(obsStatusMessage());
}

QJsonObject CoreService::obsStatusMessage() const
{
    dss::ObsStatusInfo info;
    if (!m_obs) {
        info.message = QStringLiteral("Nicht eingerichtet oder abgeschaltet");
        return dss::obsStatusMessage(info);
    }
    info.message = m_obs->message();
    if (m_obs->state() == dss::obs::ObsConnection::State::Connected) {
        info.obsVersion = m_obs->obsVersion();
        info.websocketVersion = m_obs->websocketVersion();
        const dss::obs::Scene scene = m_obs->currentScene();
        info.currentScene = {scene.uuid, scene.name};
        if (m_obsSources) {
            const QList<dss::obs::Scene> scenes = m_obsSources->scenes();
            for (const dss::obs::Scene &s : scenes)
                info.scenes.append({s.uuid, s.name});
        }
    }
    return dss::obsStatusMessage(info);
}

// --- Twitch (P13, Plan 2.7) ----------------------------------------------------------------------

#if DSS_CORE_TWITCH
void CoreService::setTwitchService(dss::twitch::TwitchService *twitch)
{
    m_twitch = twitch;
    connect(twitch, &dss::twitch::TwitchService::stateChanged, this, &CoreService::onTwitchChanged);
    applyTwitchSettings();
    onTwitchChanged();
    connectColorVoteTwitch(); // P16 B6 (colorcore.cpp)
}
#endif

void CoreService::applyTwitchSettings()
{
#if DSS_CORE_TWITCH
    if (!m_twitch || !m_settings)
        return;
    const dss::CoreSettings s = m_settings->settings();
    m_twitch->configure(s.twitchEnabled, s.twitchClientId);
#endif
}

void CoreService::onTwitchChanged()
{
#if DSS_CORE_TWITCH
    using State = dss::twitch::TwitchService::State;
    const State state = m_twitch->state();
    const dss::ConnectionState shown = state == State::Connected    ? dss::ConnectionState::Connected
                                       : state == State::Connecting ? dss::ConnectionState::Connecting
                                       : state == State::Error      ? dss::ConnectionState::Error
                                                                    : dss::ConnectionState::Off;
    if (m_connectionStates.value(dss::Connection::Twitch) != shown) {
        m_connectionStates.insert(dss::Connection::Twitch, shown);
        broadcast(dss::connectionsMessage(m_connectionStates));
    }
#endif
    // Nur bei einer Änderung: Der Dienst meldet mehrmals hintereinander.
    if (const QJsonObject status = twitchStatusMessage(); status != m_lastTwitchStatus) {
        m_lastTwitchStatus = status;
        broadcast(status);
    }
}

QJsonObject CoreService::twitchStatusMessage() const
{
    dss::TwitchStatusInfo info;
#if DSS_CORE_TWITCH
    if (m_twitch) {
        using dss::twitch::TwitchAuth;
        const auto account = [](const TwitchAuth *auth) {
            dss::TwitchAccountInfo a;
            switch (auth->state()) {
            case TwitchAuth::State::Off:
                a.state = QStringLiteral("off");
                break;
            case TwitchAuth::State::Checking:
                a.state = QStringLiteral("checking");
                break;
            case TwitchAuth::State::Ok:
                a.state = QStringLiteral("ok");
                break;
            case TwitchAuth::State::Expired:
                a.state = QStringLiteral("expired");
                break;
            case TwitchAuth::State::Error:
                a.state = QStringLiteral("error");
                break;
            }
            a.message = auth->message();
            a.login = auth->login();
            a.userId = auth->userId();
            if (!a.userId.isEmpty())
                a.missingScopes = auth->missingScopes();
            if (const auto pending = auth->pending())
                a.loginPending = dss::TwitchLoginPending{pending->userCode, pending->verificationUri.toString(),
                                                         pending->expiresAt};
            return a;
        };
        info.enabled = true;
        info.message = m_twitch->message();
        info.live = m_twitch->connection()->isLive();
        const QList<dss::twitch::EventSubConnection::Subscription> subscriptions = m_twitch->connection()->subscriptions();
        for (const auto &s : subscriptions)
            info.subscriptions.append({s.type, s.ok, s.problem});
        info.channel = account(m_twitch->channel());
        info.bot = account(m_twitch->bot());
        info.badgeProblem = m_twitch->badgeProblem();
        return dss::twitchStatusMessage(info);
    }
#endif
    info.message = QStringLiteral("Kern ohne Anbindung an Twitch gebaut");
    return dss::twitchStatusMessage(info);
}

void CoreService::handleTwitchRequest(QLocalSocket *socket, const QJsonObject &message)
{
    const QString type = dss::messageType(message);
    dss::TwitchAccountRequest request;
    QString error;
    if (!dss::parseTwitchAccountRequest(message, &request, &error)) {
        const qint64 id = dss::messageRequestId(message);
        if (id < 0)
            sendError(socket, dss::err::kInvalidMessage, error, type);
        else
            send(socket, dss::changeResultMessage(
                             {id, false, QUuid(), QString::fromLatin1(dss::err::kInvalidMessage), error}));
        return;
    }
#if DSS_CORE_TWITCH
    if (m_twitch) {
        using Account = dss::twitch::TwitchAuth::Account;
        const Account account = request.account == QLatin1String("bot") ? Account::Bot : Account::Channel;
        if (type == QLatin1String(dss::msg::kTwitchLoginStart))
            error = m_twitch->startLogin(account);
        else if (type == QLatin1String(dss::msg::kTwitchLoginCancel))
            error = m_twitch->cancelLogin(account);
        else
            error = m_twitch->logout(account);
    } else
#endif
    {
        error = QStringLiteral("Kern ohne Anbindung an Twitch gebaut.");
    }
    if (!error.isEmpty()) {
        qWarning("Twitch: %s abgelehnt: %s", qPrintable(type), qPrintable(error));
        send(socket, dss::changeResultMessage(
                         {request.requestId, false, QUuid(), QString::fromLatin1(dss::err::kRejected), error}));
        return;
    }
    send(socket, dss::changeResultMessage({request.requestId, true, QUuid(), QString(), QString()}));
}

// --- Kamera-Dienst (P15 d2, Plan P15 7.) ----------------------------------------------------------

#if DSS_CORE_CAMERA
void CoreService::setCameraService(dss::camera::CameraServiceClient *camera)
{
    using dss::camera::CameraServiceClient;
    m_camera = camera;
    connect(camera, &CameraServiceClient::stateChanged, this, &CoreService::onCameraChanged);
    connect(camera, &CameraServiceClient::statusChanged, this, &CoreService::onCameraChanged);
    connect(camera, &CameraServiceClient::eventReceived, this, &CoreService::onCameraEvent);
    applyCameraSettings();
    onCameraChanged();
}
#endif

void CoreService::applyCameraSettings()
{
#if DSS_CORE_CAMERA
    if (!m_camera || !m_settings)
        return;
    const dss::CoreSettings s = m_settings->settings();
    m_camera->configure({s.cameraEnabled, s.cameraHost, s.cameraPort});
#endif
}

QJsonObject CoreService::cameraServiceMessage() const
{
    dss::CameraServiceInfo info;
#if DSS_CORE_CAMERA
    if (m_camera) {
        using State = dss::camera::CameraServiceClient::State;
        switch (m_camera->state()) {
        case State::Off:
            info.state = QString::fromLatin1(dss::kCameraStateOff);
            break;
        case State::Connecting:
            info.state = QString::fromLatin1(dss::kCameraStateConnecting);
            break;
        case State::Connected:
            info.state = QString::fromLatin1(dss::kCameraStateConnected);
            break;
        case State::Error:
            info.state = QString::fromLatin1(dss::kCameraStateError);
            break;
        }
        info.message = m_camera->message();
        info.status = m_camera->status();
        return dss::cameraServiceMessage(info);
    }
#endif
    info.state = QString::fromLatin1(dss::kCameraStateUnavailable);
    info.message = QStringLiteral("Kern ohne Kamera-Dienst gebaut");
    return dss::cameraServiceMessage(info);
}

void CoreService::onCameraChanged()
{
    // Nur bei einer Änderung: Zustand und Stand kommen oft zusammen.
    if (const QJsonObject message = cameraServiceMessage(); message != m_lastCameraService) {
        m_lastCameraService = message;
        broadcast(message);
    }
}

void CoreService::onCameraEvent(const QString &name, const QJsonObject &data)
{
    broadcast(dss::cameraEventMessage({name, data}));
    // Ereignisfluss (Regel 14): nur bei einem neuen Stand. Der Dienst schickt status und lights auch
    // beim Anmelden (Neustart des Dienstes, neue Verbindung); gleicher Stand gibt kein Ereignis.
    const auto publish = [this](const char *type, const QString &field, const QJsonValue &value, QJsonValue *last) {
        if (!value.isArray() || value == *last)
            return;
        *last = value;
        dss::events::Event event;
        event.type = QString::fromLatin1(type);
        event.data = QJsonObject{{field, value}};
        m_events->publish(event);
    };
    if (name == QLatin1String("status"))
        publish("camera.state_changed", QStringLiteral("cameras"), data.value(QStringLiteral("cameras")), &m_lastCameraList);
    else if (name == QLatin1String("lights"))
        publish("light.changed", QStringLiteral("lights"), data.value(QStringLiteral("lights")), &m_lastLightList);
}

void CoreService::handleCameraCall(QLocalSocket *socket, const QJsonObject &message)
{
    dss::CameraCall call;
    QString error;
    if (!dss::parseCameraCall(message, &call, &error)) {
        const qint64 id = dss::messageRequestId(message);
        if (id < 0)
            sendError(socket, dss::err::kInvalidMessage, error, dss::messageType(message));
        else
            send(socket, dss::cameraResultMessage({id, 0, {}, error}));
        return;
    }
    // Feste Liste zuerst: Nicht erlaubtes geht nie an den Dienst.
    if (const QString problem = dss::checkCameraCall(call.method, call.path); !problem.isEmpty()) {
        qWarning("Kamera-Dienst: %s", qPrintable(problem));
        send(socket, dss::cameraResultMessage({call.requestId, 0, {}, problem}));
        return;
    }
#if DSS_CORE_CAMERA
    if (m_camera) {
        const QPointer<QLocalSocket> target(socket);
        const qint64 requestId = call.requestId;
        const QString label = call.method + QLatin1Char(' ') + call.path;
        const QJsonValue body = call.body ? QJsonValue(*call.body) : QJsonValue();
        m_camera->request(call.method.toLatin1(), call.path, body,
                          [this, target, requestId, label](const dss::camera::Reply &reply) {
                              // Protokoll ohne Inhalt; Bewegungen (alle 200 ms) nur bei einem Fehler.
                              if (reply.status == 0)
                                  qInfo("Kamera-Dienst: %s ohne Antwort: %s", qPrintable(label), qPrintable(reply.error));
                              else if (reply.status >= 400)
                                  qInfo("Kamera-Dienst: %s: %d %s", qPrintable(label), reply.status,
                                        qPrintable(reply.body.value(QStringLiteral("code")).toString()));
                              if (target && m_clients.contains(target.data()))
                                  send(target.data(),
                                       dss::cameraResultMessage({requestId, reply.status, reply.body, reply.error}));
                          });
        return;
    }
#endif
    send(socket, dss::cameraResultMessage({call.requestId, 0, {}, QStringLiteral("Kern ohne Kamera-Dienst gebaut.")}));
}

#if DSS_CORE_AUDIO
void CoreService::setAudioOutput(dss::AudioOutput *output, dss::Mixer *mixer)
{
    m_audioOutput = output;
    m_mixer = mixer;
#if DSS_CORE_OVERLAY_SERVER
    m_videoAudio = new dss::VideoAudio(m_store, mixer, this);
    connectVideoAudio();
#endif
    // Beide Rückrufe laufen im Thread der Schleife von PipeWire (mit deren Sperre): nur weiterreichen.
    output->onChange = [this] {
        QMetaObject::invokeMethod(this, &CoreService::onAudioChanged, Qt::QueuedConnection);
    };
    output->onLog = [this](const QString &line) {
        QMetaObject::invokeMethod(this, [line] { qInfo("Ton: %s", qPrintable(line)); }, Qt::QueuedConnection);
    };
    applyAudioSettings();
}

void CoreService::setActionAudioOutput(dss::AudioOutput *output, dss::Mixer *mixer)
{
    m_actionOutput = output;
    m_actionMixer = mixer;
    m_actionSound = new dss::ActionSound(m_store->dataDir(), mixer, output, this);
    // Wie setAudioOutput: Rückrufe im Thread des Ausgangs, nur weiterreichen.
    output->onChange = [this] {
        QMetaObject::invokeMethod(this, &CoreService::onAudioChanged, Qt::QueuedConnection);
    };
    output->onLog = [this](const QString &line) {
        QMetaObject::invokeMethod(this, [line] { qInfo("Ton Chat-Bot: %s", qPrintable(line)); }, Qt::QueuedConnection);
    };
    applyAudioSettings();
}
#endif

void CoreService::connectVideoAudio()
{
#if DSS_CORE_AUDIO && DSS_CORE_OVERLAY_SERVER
    // Erst wenn beide da sind (setOverlayServer und setAudioOutput, in beliebiger Reihenfolge)
    if (!m_videoAudio || !m_overlayServer)
        return;
    connect(m_overlayServer, &dss::OverlayServer::clockReported, m_videoAudio, &dss::VideoAudio::clockReported);
    connect(m_overlayServer, &dss::OverlayServer::pageOpened, m_videoAudio, &dss::VideoAudio::pageOpened);
    connect(m_overlayServer, &dss::OverlayServer::pageClosed, m_videoAudio, &dss::VideoAudio::pageClosed);
#endif
}

void CoreService::stopAudio()
{
#if DSS_CORE_AUDIO && DSS_CORE_OVERLAY_SERVER
    if (m_videoAudio)
        m_videoAudio->shutdown();
#endif
#if DSS_CORE_AUDIO
    if (m_actionSound)
        m_actionSound->shutdown();
#endif
}

void CoreService::applyAudioSettings()
{
#if DSS_CORE_AUDIO
    if (!m_settings)
        return;
    const QMap<QString, dss::AudioRoute> routes = m_settings->settings().audioRoutes;
    if (m_audioOutput) {
        const dss::AudioRoute route = routes.value(QString::fromLatin1(dss::kAudioPurposeVideo));
        m_mixer->setExtraDelayNs(int64_t(route.offsetMs) * 1000000);
        // Gleicher Ausgang: nichts zu tun, ausser er war wegen einer fremden Verbindung gesperrt
        // (neu gewählt, pwoutput.h).
        m_audioOutput->setTarget(route.output);
    }
    // P14 t: Ohne gewählten Ausgang legt PwOutput keinen Strom an (Plan P14, 4.3: «nur offen,
    // solange ein Ausgang gewählt ist»). Der Versatz wirkt bei freien Stimmen nicht.
    if (m_actionOutput)
        m_actionOutput->setTarget(routes.value(QString::fromLatin1(dss::kAudioPurposeActions)).output);
#endif
}

QJsonObject CoreService::audioOutputsMessage() const
{
    dss::AudioOutputsInfo info;
#if DSS_CORE_AUDIO
    if (m_audioOutput) {
        info.enabled = true;
        const QList<dss::AudioDevice> devices = m_audioOutput->devices();
        for (const dss::AudioDevice &d : devices)
            info.devices.append({d.name, d.description, d.isDefault});
        info.routes.insert(QString::fromLatin1(dss::kAudioPurposeVideo),
                           {QString::fromLatin1(dss::AudioOutput::stateName(m_audioOutput->state())),
                            m_audioOutput->stateDetail()});
    }
    // P14 t: Die Liste der Ausgänge kommt vom Ausgang der Videos (dieselbe Registry von PipeWire).
    if (m_actionOutput) {
        info.enabled = true;
        if (!m_audioOutput) {
            const QList<dss::AudioDevice> devices = m_actionOutput->devices();
            for (const dss::AudioDevice &d : devices)
                info.devices.append({d.name, d.description, d.isDefault});
        }
        info.routes.insert(QString::fromLatin1(dss::kAudioPurposeActions),
                           {QString::fromLatin1(dss::AudioOutput::stateName(m_actionOutput->state())),
                            m_actionOutput->stateDetail()});
    }
#endif
    return dss::audioOutputsMessage(info);
}

void CoreService::onAudioChanged()
{
    const QJsonObject message = audioOutputsMessage();
    if (message == m_lastAudioOutputs)
        return;
    m_lastAudioOutputs = message;
    broadcast(message);
}

QJsonObject CoreService::settingsMessage() const
{
    dss::SettingsInfo info{m_settings->settings(), dss::kPortMin, dss::kPortMax, m_settings->path(),
                           m_settings->fileError()};
    info.obsPasswordSet = m_obsSecrets && m_obsSecrets->isSet();
#if DSS_CORE_TWITCH
    info.twitchClientSecretSet = m_twitch && m_twitch->clientSecretSet();
#endif
    info.youtubeClientSecretSet = youtubeClientSecretSet(); // P16 A12
    return dss::settingsMessage(info);
}

void CoreService::handleSettingsUpdate(QLocalSocket *socket, const QJsonObject &message)
{
    dss::SettingsUpdate update;
    QString error;
    if (!dss::parseSettingsUpdate(message, &update, &error)) {
        const qint64 id = dss::messageRequestId(message);
        if (id < 0) {
            sendError(socket, dss::err::kInvalidMessage, error, dss::messageType(message));
        } else {
            qWarning("Einstellungen ungültig: %s", qPrintable(error));
            send(socket, dss::changeResultMessage(
                             {id, false, QUuid(), QString::fromLatin1(dss::err::kInvalidMessage), error}));
        }
        return;
    }
    const auto reject = [this, socket, &update](const QString &text) {
        qWarning("Einstellungen abgelehnt: %s", qPrintable(text));
        send(socket, dss::changeResultMessage({update.requestId, false, QUuid(),
                                               QString::fromLatin1(dss::err::kRejected), text}));
    };
    // P10c: Das Passwort wird zuerst geschrieben; eine Abweisung muss also vorher feststehen.
    const dss::CoreSettingsChange change{update.port,          update.homeAddress,    update.obsEnabled,
                                         update.obsHost,       update.obsPort,        update.audioRoutes,
                                         update.twitchEnabled, update.twitchClientId, update.cameraEnabled,
                                         update.cameraHost,    update.cameraPort,     update.youtubeEnabled,
                                         update.youtubeClientId, update.youtubeQuota,
                                         update.colorVoteCost, update.colorVoteHalfLifeMinutes, // P16 B6
                                         update.colorMode,     update.colorCycleMinutes,        // P17 B1
                                         update.colorFixedHue};                                 // P17b-1
    if (update.twitchClientSecret && !m_twitch) {
        reject(QStringLiteral("Der Kern kann das Client Secret nicht ablegen (ohne Twitch gebaut)."));
        return;
    }
    if (update.youtubeClientSecret && !m_youtube) { // P16 A12
        reject(QStringLiteral("Der Kern kann das Client Secret von Google nicht ablegen (ohne YouTube gebaut)."));
        return;
    }
    if (!change.isEmpty()) {
        if (const QString e = m_settings->checkChange(change); !e.isEmpty()) {
            reject(e);
            return;
        }
    } else if (!m_settings->fileError().isEmpty()) {
        reject(QStringLiteral("Einstellungen nicht änderbar: %1").arg(m_settings->fileError()));
        return;
    }
    if (!update.obsPassword) {
        writeTwitchSecret(socket, update, false);
        return;
    }
    if (!m_obsSecrets) {
        reject(QStringLiteral("Der Kern kann das Passwort nicht ablegen."));
        return;
    }
    if (update.obsPassword->isEmpty()) {
        if (!m_obsSecrets->remove(&error)) {
            reject(error);
            return;
        }
        qInfo("OBS: Passwort gelöscht");
        writeTwitchSecret(socket, update, true);
        return;
    }
    // systemd-creds läuft als eigener Prozess: Die Antwort kommt später (Abschnitt «Einstellungen»).
    QPointer<QLocalSocket> target(socket);
    m_obsSecrets->write(*update.obsPassword, [this, target, update](const QString &failure) {
        QLocalSocket *connected = target && m_clients.contains(target.data()) ? target.data() : nullptr;
        if (!failure.isEmpty()) {
            qWarning("Einstellungen abgelehnt: %s", qPrintable(failure));
            if (connected)
                send(connected, dss::changeResultMessage({update.requestId, false, QUuid(),
                                                          QString::fromLatin1(dss::err::kRejected), failure}));
            return;
        }
        qInfo("OBS: Passwort verschlüsselt gespeichert");
        writeTwitchSecret(connected, update, true);
    });
}

void CoreService::writeTwitchSecret(QLocalSocket *socket, const dss::SettingsUpdate &update, bool passwordChanged)
{
#if DSS_CORE_TWITCH
    if (update.twitchClientSecret && m_twitch) {
        const auto reject = [this](QLocalSocket *target, qint64 requestId, const QString &text) {
            qWarning("Einstellungen abgelehnt: %s", qPrintable(text));
            if (target)
                send(target, dss::changeResultMessage({requestId, false, QUuid(),
                                                       QString::fromLatin1(dss::err::kRejected), text}));
        };
        if (update.twitchClientSecret->isEmpty()) {
            QString error;
            if (!m_twitch->removeClientSecret(&error)) {
                reject(socket, update.requestId, error);
                return;
            }
            writeYouTubeSecret(socket, update, passwordChanged, true); // P16 A12
            return;
        }
        // systemd-creds läuft als eigener Prozess: Die Antwort kommt später.
        QPointer<QLocalSocket> target(socket);
        m_twitch->writeClientSecret(*update.twitchClientSecret,
                                    [this, target, update, passwordChanged, reject](const QString &failure) {
                                        QLocalSocket *connected =
                                            target && m_clients.contains(target.data()) ? target.data() : nullptr;
                                        if (!failure.isEmpty()) {
                                            reject(connected, update.requestId, failure);
                                            return;
                                        }
                                        writeYouTubeSecret(connected, update, passwordChanged, true); // P16 A12
                                    });
        return;
    }
#endif
    writeYouTubeSecret(socket, update, passwordChanged, false); // P16 A12
}

void CoreService::finishSettingsUpdate(QLocalSocket *socket, const dss::SettingsUpdate &update,
                                       bool passwordChanged, bool secretChanged)
{
    const auto reply = [this, socket](const dss::ChangeResult &result) {
        if (socket)
            send(socket, dss::changeResultMessage(result));
    };
    const dss::CoreSettingsChange change{update.port,          update.homeAddress,    update.obsEnabled,
                                         update.obsHost,       update.obsPort,        update.audioRoutes,
                                         update.twitchEnabled, update.twitchClientId, update.cameraEnabled,
                                         update.cameraHost,    update.cameraPort,     update.youtubeEnabled,
                                         update.youtubeClientId, update.youtubeQuota,
                                         update.colorVoteCost, update.colorVoteHalfLifeMinutes, // P16 B6
                                         update.colorMode,     update.colorCycleMinutes,        // P17 B1
                                         update.colorFixedHue};                                 // P17b-1
    const dss::CoreSettings before = m_settings->settings();
    QString error;
    if (!change.isEmpty() && !m_settings->change(change, &error)) {
        qWarning("Einstellungen abgelehnt: %s", qPrintable(error));
        reply({update.requestId, false, QUuid(), QString::fromLatin1(dss::err::kRejected), error});
        return;
    }
    if (!(m_settings->settings() == before))
        settingsApplied();
    else if (passwordChanged || secretChanged)
        broadcast(settingsMessage()); // obs_password_set, twitch_client_secret_set, youtube_client_secret_set
    // Auch bei gleichen Werten: «OK» im Dialog versucht es nach 4009, 4010, 4011 wieder (Plan 1.7).
    applyObsSettings(passwordChanged);
    applyTwitchSettings();
    applyCameraSettings();
    applyYouTubeSettings(); // P16 A12
    applyColorVoteSettings(); // P16 B6 (colorcore.cpp)
    // P12b b3: ebenso ein durch eine fremde Verbindung gesperrter Ausgang
    if (!update.audioRoutes.isEmpty())
        applyAudioSettings();
    reply({update.requestId, true, QUuid(), QString(), QString()});
}

// P10, Punkt 77: ungültige kern.ini umbenennen und mit Standardwerten neu schreiben.
void CoreService::handleSettingsReset(QLocalSocket *socket, const QJsonObject &message)
{
    qint64 requestId = 0;
    QString error;
    if (!dss::parseResetSettings(message, &requestId, &error)) {
        sendError(socket, dss::err::kInvalidMessage, error, dss::messageType(message));
        return;
    }
    QString renamed;
    QStringList log;
    if (!m_settings->resetInvalid(QDateTime::currentDateTime(), &renamed, &log, &error)) {
        qWarning("Einstellungen nicht zurückgesetzt: %s", qPrintable(error));
        send(socket, dss::changeResultMessage({requestId, false, QUuid(),
                                               QString::fromLatin1(dss::err::kRejected), error}));
        return;
    }
    for (const QString &line : std::as_const(log))
        qInfo("%s", qPrintable(line));
    settingsApplied();
    applyObsSettings();
    applyTwitchSettings();
    applyCameraSettings();
    applyYouTubeSettings(); // P16 A12
    applyColorVoteSettings(); // P16 B6 (colorcore.cpp)
    applyAudioSettings();
    send(socket, dss::changeResultMessage(
                     {requestId, true, QUuid(), QString(), QString(),
                      QStringLiteral("Auf Standardwerte zurückgesetzt. Die ungültige Datei heisst jetzt %1.")
                          .arg(QFileInfo(renamed).fileName())}));
}

void CoreService::settingsApplied()
{
    const dss::CoreSettings after = m_settings->settings();
    qInfo("Einstellungen geändert: Port %d, Adresse im Heimnetz %s, OBS %s", after.port,
          after.homeAddress.isEmpty() ? "leer" : qPrintable(after.homeAddress),
          after.obsEnabled ? qPrintable(QStringLiteral("%1:%2").arg(after.obsHost).arg(after.obsPort)) : "aus");
    for (auto it = after.audioRoutes.constBegin(); it != after.audioRoutes.constEnd(); ++it)
        qInfo("Einstellungen Ton %s: Ausgang %s, Versatz %d ms", qPrintable(it.key()),
              it.value().output.isEmpty() ? "keiner" : qPrintable(it.value().output), it.value().offsetMs);
    qInfo("Einstellungen Twitch: %s, Client-ID %s", after.twitchEnabled ? "ein" : "aus",
          after.twitchClientId.isEmpty() ? "leer" : "gesetzt");
    qInfo("Einstellungen Kamera-Dienst: %s",
          after.cameraEnabled ? qPrintable(QStringLiteral("%1:%2").arg(after.cameraHost).arg(after.cameraPort)) : "aus");
    qInfo("Einstellungen YouTube: %s, Client-ID %s, Kontingent %d", after.youtubeEnabled ? "ein" : "aus",
          after.youtubeClientId.isEmpty() ? "leer" : "gesetzt", after.youtubeQuota);
    broadcast(settingsMessage());
    updateBrowserSources();
    updateObsSources();
#if DSS_CORE_OVERLAY_SERVER
    // Neuer Port oder neue Adresse: Server neu starten (Teil A 2)
    if (m_overlayServer)
        m_overlayServer->configure(after.port, after.homeAddress);
#endif
}

void CoreService::send(QLocalSocket *socket, const QJsonObject &message)
{
    socket->write(dss::encodeMessage(message));
}

void CoreService::sendError(QLocalSocket *socket, const char *code, const QString &text,
                            const QString &request)
{
    qWarning("Fehler an Verbindung: %s: %s", code, qPrintable(text));
    send(socket, dss::errorMessage({QString::fromLatin1(code), text, request}));
}

void CoreService::broadcast(const QJsonObject &message)
{
    const QByteArray line = dss::encodeMessage(message);
    for (auto it = m_clients.cbegin(); it != m_clients.cend(); ++it) {
        if (it->greeted)
            it.key()->write(line);
    }
}

void CoreService::handleSubscribeEvents(QLocalSocket *socket, Client &client, const QJsonObject &message)
{
    dss::SubscribeEvents request;
    QString error;
    if (!dss::parseSubscribeEvents(message, &request, &error)) {
        sendError(socket, dss::err::kInvalidMessage, error, dss::messageType(message));
        return;
    }
    client.eventTypes = request.types;
    client.eventsInHistory.clear();
    qInfo("Ereignisse: %s bestellt %s%s", qPrintable(client.hello.program),
          request.types.isEmpty() ? "nichts" : qPrintable(request.types.join(QLatin1Char(' '))),
          request.history ? " mit Verlauf" : "");
    if (!request.history)
        return;
    // Ereignisse, die schon im Verlauf stehen, aber noch nicht verteilt sind (Zustellung verzögert),
    // kommen nicht noch einmal als event.
    const QList<dss::events::Event> all = m_events->history(dss::events::eventTypeNames());
    qsizetype first = 0;
    for (qsizetype i = all.size() - 1; i >= 0; --i) {
        if (all.at(i).id == m_lastDeliveredEvent) {
            first = i + 1;
            break;
        }
    }
    for (qsizetype i = first; i < all.size(); ++i)
        client.eventsInHistory.insert(all.at(i).id);
    send(socket, dss::eventHistoryMessage(m_events->history(request.types)));
}

void CoreService::onEvent(const dss::events::Event &event)
{
    m_lastDeliveredEvent = event.id;
    QByteArray line;
    for (auto it = m_clients.begin(); it != m_clients.end(); ++it) {
        if (it->eventsInHistory.remove(event.id) || !it->greeted
            || !dss::events::matchesFilters(event.type, it->eventTypes))
            continue;
        QLocalSocket *socket = it.key();
        // Gegendruck (Plan 1.5): Ein Fenster, das nicht liest, bremst den Kern nicht.
        if (socket->bytesToWrite() > dss::kEventBacklogBytes) {
            if (it->droppedEvents++ == 0)
                qWarning("Ereignisse: %s liest nicht (mehr als %lld Byte ungesendet), verwerfe Ereignisse",
                         qPrintable(it->hello.program), static_cast<long long>(dss::kEventBacklogBytes));
            continue;
        }
        reportDroppedEvents(socket);
        if (line.isEmpty())
            line = dss::encodeMessage(dss::eventMessage(event));
        socket->write(line);
    }
}

void CoreService::reportDroppedEvents(QLocalSocket *socket)
{
    const auto it = m_clients.find(socket);
    if (it == m_clients.end() || it->droppedEvents == 0 || socket->bytesToWrite() > dss::kEventBacklogBytes)
        return;
    const qint64 count = it->droppedEvents;
    it->droppedEvents = 0;
    qInfo("Ereignisse: %s liest wieder, verworfen: %lld", qPrintable(it->hello.program),
          static_cast<long long>(count));
    send(socket, dss::eventsDroppedMessage(count));
}

void CoreService::sampleStats()
{
    const qint64 elapsed = m_sinceLastSample.restart();
    m_lastStats = m_sampler.sample(elapsed);
    broadcast(dss::statsMessage(*m_lastStats));
}

void CoreService::handleChange(QLocalSocket *socket, const QJsonObject &message)
{
    dss::ChangeRequest request;
    QString error;
    if (!dss::parseChangeRequest(message, &request, &error)) {
        const qint64 id = dss::messageRequestId(message);
        if (id < 0) {
            sendError(socket, dss::err::kInvalidMessage, error, dss::messageType(message));
        } else {
            qWarning("Änderung %s ungültig: %s", qPrintable(dss::messageType(message)), qPrintable(error));
            send(socket, dss::changeResultMessage(
                             {id, false, QUuid(), QString::fromLatin1(dss::err::kInvalidMessage), error}));
        }
        return;
    }
    dss::MediaUse use = dss::MediaUse::Image;
    const QString file = m_importer ? fileToImport(request, &use) : QString();
    if (!file.isEmpty()) {
        // Zuerst übernehmen (Thread), dann ändern (onImportFinished). Kennungen jetzt schon
        // prüfen, damit eine falsche Kennung nicht erst nach dem Kopieren auffällt; nach dem
        // Übernehmen prüft applyChange sie nochmals (Overlay oder Quelle können inzwischen
        // gelöscht sein).
        if (std::optional<dss::ChangeResult> failure = checkIds(request)) {
            failure->requestId = request.requestId;
            qWarning("Änderung %s abgelehnt: %s", qPrintable(request.type), qPrintable(failure->message));
            send(socket, dss::changeResultMessage(*failure));
            return;
        }
        const quint64 job = m_importer->start(file, use);
        PendingImport pending{socket, request, file, {}};
        pending.timer.start();
        m_imports.insert(job, pending);
        qInfo("Übernehme %s für %s (%lld laufend)", qPrintable(file), qPrintable(request.type),
              static_cast<long long>(m_imports.size()));
        broadcastImportProgress();
        return;
    }
    finishChange(socket, request, nullptr);
}

void CoreService::finishChange(QLocalSocket *socket, const dss::ChangeRequest &request,
                               const ImportedFile *imported)
{
    const QList<dss::Overlay> before = m_store->overlays();
    const QJsonObject listBefore = listMessage();
    // P10c, F8: Vor dem Löschen merken, die Zuordnung fällt danach weg.
    const QString obsSource = m_obsSources && request.type == QLatin1String(dss::msg::kRemoveOverlay)
                                  ? m_obsSources->inputNameOf(request.overlayId)
                                  : QString();
    dss::ChangeResult result = applyChange(request, imported);
    result.requestId = request.requestId;
    if (result.ok && !obsSource.isEmpty())
        result.warning = QStringLiteral("Die Quelle «%1» bleibt in OBS und ist leer. Das Studio löscht nichts "
                                        "in OBS.").arg(obsSource);
    // Hinweis zum Videoformat (P10b, Punkt 81) zu einem Hinweis der Änderung dazu.
    if (result.ok && imported && !imported->warning.isEmpty())
        result.warning = result.warning.isEmpty()
                             ? imported->warning
                             : result.warning + QLatin1Char(' ') + imported->warning;
    // Zuerst an alle (auch an das Fenster, das die Änderung geschickt hat), dann die Antwort:
    // Das Fenster übernimmt den Zustand nur aus diesen Nachrichten (Teil A).
    broadcastDifferences(before, listBefore);
    broadcastMediaListIfChanged();
    updateBrowserSources();
    updateObsSources();
    if (m_store->hasPendingWrites())
        m_saver->changed();
    if (!result.ok)
        qWarning("Änderung %s abgelehnt: %s", qPrintable(request.type), qPrintable(result.message));
    // Ist das Fenster inzwischen getrennt (nach einem Übernehmen), gilt die Änderung trotzdem.
    if (socket && m_clients.contains(socket))
        send(socket, dss::changeResultMessage(result));
}

QString CoreService::fileToImport(const dss::ChangeRequest &r, dss::MediaUse *use) const
{
    using namespace dss;
    const QString &type = r.type;
    // Seit P10b auch Bild und Video aus der Medienliste: ein Verweis "media/…" ist schon übernommen.
    const bool reference = validateMediaReference(r.file).isEmpty();
    if (type == QLatin1String(msg::kAddImageSource) || type == QLatin1String(msg::kReplaceImageFile)) {
        *use = MediaUse::Image;
        return reference ? QString() : r.file;
    }
    if (type == QLatin1String(msg::kAddVideoSource)) {
        *use = MediaUse::Video;
        return reference ? QString() : r.file;
    }
    if (type == QLatin1String(msg::kAddMedia)) {
        // Art aus der Endung; eine unbekannte Endung weist applyChange ohne Übernehmen ab.
        const std::optional<MediaKind> kind = mediaKindOf(r.file);
        if (!kind)
            return {};
        *use = mediaUseOf(*kind);
        return r.file;
    }
    if (type == QLatin1String(msg::kAddTextSource)) {
        *use = MediaUse::Font;
        return defaultTextFontFile();
    }
    // Schrift: ein Verweis "media/…" ist schon übernommen.
    if (type == QLatin1String(msg::kSetTextFont) && !validateMediaReference(r.file).isEmpty()) {
        *use = MediaUse::Font;
        return r.file;
    }
    return {};
}

void CoreService::onImportFinished(quint64 job, const dss::MediaImportResult &result)
{
    const auto it = m_imports.find(job);
    if (it == m_imports.end())
        return;
    const PendingImport pending = *it;
    m_imports.erase(it);
    const double seconds = pending.timer.elapsed() / 1000.0;
    const auto reply = [this, &pending](const char *code, const QString &message) {
        const dss::ChangeResult failure{pending.request.requestId, false, QUuid(),
                                        QString::fromLatin1(code), message};
        qWarning("Änderung %s abgelehnt: %s", qPrintable(pending.request.type), qPrintable(message));
        if (pending.socket && m_clients.contains(pending.socket.data()))
            send(pending.socket.data(), dss::changeResultMessage(failure));
    };
    if (pending.canceled || result.canceled) {
        // P10b, Punkt 73: vom Nutzer abgebrochen. War die Kopie schon fertig und neu, wird sie
        // gelöscht (removeCanceledCopies); es bleibt nichts in media/.
        if (!result.reference.isEmpty() && !result.existed)
            m_canceledCopies.insert(result.reference);
        qInfo("Übernehmen von %s abgebrochen nach %.1f s", qPrintable(pending.file), seconds);
        reply(dss::err::kCanceled,
              QStringLiteral("Übernehmen von %1 abgebrochen.").arg(QFileInfo(pending.file).fileName()));
        removeCanceledCopies();
        broadcastImportProgress();
        return;
    }
    if (result.reference.isEmpty()) {
        qWarning("Übernehmen von %s gescheitert nach %.1f s: %s", qPrintable(pending.file), seconds,
                 qPrintable(result.error));
        reply(dss::err::kRejected, result.error);
        broadcastImportProgress();
        return;
    }
    qInfo("Übernommen: %s → %s (%.1f MiB, %.1f s%s)", qPrintable(pending.file),
          qPrintable(result.reference), result.bytes / 1048576.0, seconds,
          result.existed ? ", war schon vorhanden" : "");
    // Eine andere, abgebrochene Übernahme mit demselben Inhalt darf die Kopie jetzt nicht löschen.
    m_canceledCopies.remove(result.reference);
    // Ursprünglicher Dateiname in die Medienliste (P10b, Teil A 1); gab es die Datei schon,
    // bleiben Name und Ordner.
    const QString fileName = QFileInfo(pending.file).fileName();
    const dss::MediaEntry *known = m_store->mediaLibrary().entry(result.reference);
    const QString knownName = known ? known->name : QString();
    const QUuid folder = pending.request.type == QLatin1String(dss::msg::kAddMedia)
                             ? pending.request.folderId : QUuid();
    QString recordError;
    if (!m_store->recordMedia(result.reference, fileName, folder, &recordError))
        qWarning("Medienliste: %s", qPrintable(recordError));
    ImportedFile imported{result.reference, fileName, m_store->browserProblem(result.reference, fileName)};
    if (!imported.warning.isEmpty())
        qWarning("%s", qPrintable(imported.warning));
    if (pending.request.type == QLatin1String(dss::msg::kAddMedia) && !knownName.isEmpty()) {
        const QString same = QStringLiteral("%1 ist schon in der Medienliste (als «%2»), Name und "
                                            "Ordner bleiben.").arg(fileName, knownName);
        imported.warning = imported.warning.isEmpty() ? same : same + QLatin1Char(' ') + imported.warning;
    }
    finishChange(pending.socket.data(), pending.request, &imported);
    removeCanceledCopies();
    broadcastImportProgress();
}

dss::MediaListData CoreService::mediaListData() const
{
    dss::MediaListData data;
    const dss::MediaLibrary &library = m_store->mediaLibrary();
    const dss::MediaUsages usages = m_store->mediaUsages();
    data.folders = library.folders;
    data.error = m_store->mediaLibraryError();
    for (const dss::MediaEntry &e : library.files) {
        dss::MediaFileData f;
        f.entry = e;
        f.kind = dss::mediaKindOf(e.file).value_or(dss::MediaKind::Image);
        f.bytes = std::max<qint64>(m_store->mediaBytes(e.file), 0);
        f.codec = m_store->videoCodec(e.file);
        f.durationMs = m_store->mediaDurationMs(e.file);
        f.browserProblem = m_store->browserProblem(e.file);
        f.usedIn = usages.value(e.file);
        data.files.append(f);
    }
    return data;
}

void CoreService::broadcastMediaListIfChanged()
{
    const QJsonObject media = dss::mediaListMessage(mediaListData());
    if (media == m_lastMediaList)
        return;
    m_lastMediaList = media;
    broadcast(media);
}

void CoreService::broadcastImportProgress()
{
    QList<dss::ImportProgressData> list;
    for (auto it = m_imports.cbegin(); it != m_imports.cend(); ++it) {
        if (it->canceled)
            continue; // abgebrochen: verschwindet sofort aus der Liste
        qint64 done = 0;
        qint64 total = 0;
        if (m_importer)
            m_importer->progress(it.key(), &done, &total);
        const int percent = total > 0 ? int(std::clamp<qint64>(done * 100 / total, 0, 100)) : 0;
        const QUuid folder = it->request.type == QLatin1String(dss::msg::kAddMedia)
                                 ? it->request.folderId : QUuid();
        list.append({qint64(it.key()), QFileInfo(it->file).fileName(), folder, percent});
    }
    std::sort(list.begin(), list.end(), [](const auto &a, const auto &b) { return a.importId < b.importId; });
    const QJsonObject message = dss::importProgressMessage(list);
    if (message != m_lastProgress) {
        m_lastProgress = message;
        broadcast(message);
    }
    if (list.isEmpty())
        m_progressTimer->stop();
    else if (!m_progressTimer->isActive())
        m_progressTimer->start();
}

dss::ChangeResult CoreService::cancelImport(const dss::ChangeRequest &r)
{
    const auto it = m_imports.find(quint64(r.importId));
    if (it == m_imports.end() || it->canceled || !m_importer || !m_importer->cancel(quint64(r.importId)))
        return {0, false, QUuid(), QString::fromLatin1(dss::err::kRejected),
                QStringLiteral("Keine laufende Übernahme mit der Nummer %1 (schon fertig?).")
                    .arg(r.importId)};
    it->canceled = true;
    qInfo("Übernehmen von %s: Abbruch erbeten", qPrintable(it->file));
    broadcastImportProgress();
    return {0, true, QUuid(), QString(), QString()};
}

void CoreService::removeCanceledCopies()
{
    if (!m_imports.isEmpty() || m_canceledCopies.isEmpty())
        return;
    const dss::MediaUsages usages = m_store->mediaUsages();
    for (const QString &reference : std::as_const(m_canceledCopies)) {
        if (m_store->mediaLibrary().entry(reference) || !usages.value(reference).isEmpty())
            continue; // inzwischen anders übernommen oder verwendet
        QFile file(m_store->mediaFilePath(reference));
        if (file.remove())
            qInfo("Abgebrochene Kopie gelöscht: %s", qPrintable(reference));
        else if (file.exists())
            qWarning("Abgebrochene Kopie nicht gelöscht: %s (%s)", qPrintable(reference),
                     qPrintable(file.errorString()));
    }
    m_canceledCopies.clear();
}

std::optional<dss::ChangeResult> CoreService::checkIds(const dss::ChangeRequest &r) const
{
    using namespace dss;
    const auto fail = [](const char *code, const QString &message) {
        return ChangeResult{0, false, QUuid(), QString::fromLatin1(code), message};
    };
    const QString type = r.type;
    const auto is = [&type](const char *name) { return type == QLatin1String(name); };
    const QString idText = r.overlayId.toString(QUuid::WithoutBraces);

    // P10b: Änderungen der Medien betreffen kein Overlay; ihre Ordner sind die der Medienliste.
    const bool media = is(msg::kAddMedia) || is(msg::kRenameMedia) || is(msg::kMoveMedia)
                       || is(msg::kRemoveMedia) || is(msg::kCreateMediaFolder)
                       || is(msg::kRenameMediaFolder) || is(msg::kRemoveMediaFolder)
                       || is(msg::kMoveMediaFolder) || is(msg::kSetMediaFolderExpanded)
                       || is(msg::kCancelImport);
    if (media) {
        const MediaLibrary &library = m_store->mediaLibrary();
        const auto missing = [&library](const QUuid &id) { return !id.isNull() && !library.folder(id); };
        const bool folderRequired = is(msg::kRenameMediaFolder) || is(msg::kRemoveMediaFolder)
                                    || is(msg::kMoveMediaFolder) || is(msg::kSetMediaFolderExpanded);
        const QUuid bad = (folderRequired && !library.folder(r.folderId)) ? r.folderId
                          : ((is(msg::kAddMedia) || is(msg::kMoveMedia)) && missing(r.folderId)) ? r.folderId
                          : ((is(msg::kCreateMediaFolder) || is(msg::kMoveMediaFolder)) && missing(r.parentId))
                              ? r.parentId
                              : QUuid();
        if (!bad.isNull())
            return fail(err::kUnknownFolder, QStringLiteral("Kein Ordner der Medienliste mit der "
                                                            "Kennung %1").arg(bad.toString(QUuid::WithoutBraces)));
        if (folderRequired && r.folderId.isNull())
            return fail(err::kUnknownFolder, QStringLiteral("Kein Ordner angegeben"));
        return std::nullopt;
    }
    const bool needsOverlay = !is(msg::kCreateOverlay) && !is(msg::kCreateFolder)
                                  && !is(msg::kRenameFolder) && !is(msg::kRemoveFolder)
                                  && !is(msg::kMoveFolder) && !is(msg::kSetFolderExpanded);
    const Overlay *overlay = m_store->overlay(r.overlayId);
    if (needsOverlay && !overlay)
        return fail(err::kUnknownOverlay, QStringLiteral("Kein Overlay mit der Kennung %1").arg(idText));
    const bool needsSource = is(msg::kRemoveSource) || is(msg::kMoveSource) || is(msg::kUpdateSource)
                             || is(msg::kSetTextFont) || is(msg::kReplaceImageFile);
    if (needsSource && sourceIndex(*overlay, r.sourceId) < 0)
        return fail(err::kUnknownSource, QStringLiteral("Keine Quelle mit der Kennung %1 im Overlay «%2»")
                                             .arg(r.sourceId.toString(QUuid::WithoutBraces), overlay->name));
    const bool needsFolder = is(msg::kRenameFolder) || is(msg::kRemoveFolder) || is(msg::kMoveFolder)
                             || is(msg::kSetFolderExpanded)
                             || (is(msg::kMoveOverlay) && !r.folderId.isNull());
    if (needsFolder && !m_store->layout().folder(r.folderId))
        return fail(err::kUnknownFolder, QStringLiteral("Kein Ordner mit der Kennung %1")
                                             .arg(r.folderId.toString(QUuid::WithoutBraces)));
    return std::nullopt;
}

dss::ChangeResult CoreService::applyChange(const dss::ChangeRequest &r, const ImportedFile *imported)
{
    using namespace dss;
    const auto fail = [](const char *code, const QString &message) {
        return ChangeResult{0, false, QUuid(), QString::fromLatin1(code), message};
    };
    const auto done = [](bool ok, const QString &error, const QUuid &id = QUuid()) {
        return ok ? ChangeResult{0, true, id, QString(), QString()}
                  : ChangeResult{0, false, QUuid(), QString::fromLatin1(err::kRejected), error};
    };
    const QString type = r.type;
    const auto is = [&type](const char *name) { return type == QLatin1String(name); };

    // Kennungen zuerst prüfen, damit das Fenster den Grund unterscheiden kann.
    if (std::optional<ChangeResult> failure = checkIds(r))
        return *failure;
    // Schon übernommene Datei (Thread, P10-vor) statt des Pfads des Nutzers.
    const QString file = imported ? imported->reference : r.file;
    // Aus der Medienliste (P10b): Name der Quelle = Name in der Liste.
    const QString sourceName = imported ? imported->sourceName
                               : validateMediaReference(file).isEmpty() ? m_store->mediaName(file)
                                                                        : QString();

    QString error;
    if (is(msg::kCreateOverlay)) {
        const QUuid id = m_store->createOverlay(r.name, r.width, r.height, &error);
        return done(!id.isNull(), error, id);
    }
    if (is(msg::kRenameOverlay))
        return done(m_store->renameOverlay(r.overlayId, r.name, r.changeAddress, &error), error);
    if (is(msg::kCopyOverlay)) {
        const QUuid id = m_store->copyOverlay(r.overlayId, &error);
        return done(!id.isNull(), error, id);
    }
    if (is(msg::kRemoveOverlay))
        return done(m_store->removeOverlay(r.overlayId, &error), error);
    if (is(msg::kMoveOverlay))
        return done(m_store->moveOverlayInList(r.overlayId, r.folderId, r.index, &error), error);
    if (is(msg::kCreateFolder)) {
        const QUuid id = m_store->createFolder(r.name, &error);
        return done(!id.isNull(), error, id);
    }
    if (is(msg::kRenameFolder))
        return done(m_store->renameFolder(r.folderId, r.name, &error), error);
    if (is(msg::kRemoveFolder))
        return done(m_store->removeFolder(r.folderId, &error), error);
    if (is(msg::kMoveFolder))
        return done(m_store->moveFolderInList(r.folderId, r.index, &error), error);
    if (is(msg::kSetFolderExpanded))
        return done(m_store->setFolderExpanded(r.folderId, r.expanded, &error), error);
    if (is(msg::kAddImageSource) || is(msg::kAddVideoSource)) {
        // Grösse der Datei (P09, Entscheid 6); nicht lesbar: Grösse des Overlays und Hinweis.
        // Video: Standard «nicht wiederholen» und «nicht anhalten» (docs/01-festlegungen.md).
        QString warning;
        const QUuid id = is(msg::kAddImageSource)
                             ? m_store->addImageSource(r.overlayId, file, &error, &warning, sourceName)
                             : m_store->addVideoSource(r.overlayId, file, false, &error, &warning,
                                                       false, sourceName);
        ChangeResult result = done(!id.isNull(), error, id);
        if (result.ok && (r.centerX || r.insertIndex)) {
            // P10b, Teil B 6: Mitte an der abgelegten Stelle (ganze Pixel), Stelle in der
            // Zeichenreihenfolge. Gilt im Speicher zusammen mit dem Hinzufügen; die Fenster
            // bekommen ein overlay_changed mit dem Endstand.
            const Overlay *o = m_store->overlay(r.overlayId);
            const Source &added = o->sources.at(sourceIndex(*o, id));
            bool placed = true;
            if (r.centerX) {
                SourceChanges c;
                c.x = *r.centerX - added.width / 2;
                c.y = *r.centerY - added.height / 2;
                placed = m_store->updateSource(r.overlayId, id, c, &error);
            }
            if (placed && r.insertIndex)
                placed = m_store->moveSource(r.overlayId, id, *r.insertIndex, &error);
            if (!placed)
                warning = QStringLiteral("Quelle an Lage 0/0 hinzugefügt: ") + error;
        }
        if (result.ok && !warning.isEmpty()) {
            qWarning("%s", qPrintable(warning));
            result.warning = warning;
        }
        return result;
    }
    if (is(msg::kAddMedia)) {
        if (imported)
            return done(true, QString()); // übernommen und aufgenommen in onImportFinished
        // Ohne Thread (Schalter DSS_CORE_IMPORT_THREAD aus) oder unbekannte Endung
        const std::optional<MediaKind> kind = mediaKindOf(r.file);
        if (!kind) {
            QStringList all;
            for (MediaKind k : kMediaKinds)
                all.append(allowedMediaSuffixes(mediaUseOf(k)));
            return fail(err::kRejected, QStringLiteral("Endung «%1» nicht erlaubt, erlaubt sind: %2.")
                                            .arg(QFileInfo(r.file).suffix(), all.join(QStringLiteral(", "))));
        }
        const QString reference = m_store->importMedia(r.file, mediaUseOf(*kind), &error, r.folderId);
        if (reference.isEmpty())
            return fail(err::kRejected, error);
        ChangeResult result = done(true, QString());
        result.warning = m_store->browserProblem(reference, QFileInfo(r.file).fileName());
        return result;
    }
    if (is(msg::kRenameMedia))
        return done(m_store->renameMedia(r.file, r.name, &error), error);
    if (is(msg::kMoveMedia))
        return done(m_store->moveMediaFile(r.file, r.folderId, &error), error);
    if (is(msg::kRemoveMedia)) {
        // Teil A 2: nur ungenutzte Dateien
        if (const QList<MediaUsage> used = m_store->mediaUsages().value(r.file); !used.isEmpty())
            return fail(err::kInUse, QStringLiteral("«%1» lässt sich nicht löschen, %2.")
                                         .arg(m_store->mediaName(r.file), usageText(used)));
        const QString name = m_store->mediaName(r.file);
        const bool ok = m_store->removeMedia(r.file, &error);
        if (ok)
            qInfo("Mediendatei gelöscht: %s (%s)", qPrintable(r.file), qPrintable(name));
        return done(ok, error);
    }
    if (is(msg::kCreateMediaFolder)) {
        const QUuid id = m_store->createMediaFolder(r.name, r.parentId, &error);
        return done(!id.isNull(), error, id);
    }
    if (is(msg::kRenameMediaFolder))
        return done(m_store->renameMediaFolder(r.folderId, r.name, &error), error);
    if (is(msg::kRemoveMediaFolder))
        return done(m_store->removeMediaFolder(r.folderId, &error), error);
    if (is(msg::kMoveMediaFolder))
        return done(m_store->moveMediaFolder(r.folderId, r.parentId, &error), error);
    if (is(msg::kSetMediaFolderExpanded))
        return done(m_store->setMediaFolderExpanded(r.folderId, r.expanded, &error), error);
    if (is(msg::kCancelImport))
        return cancelImport(r);
    if (is(msg::kSetOverlaySize))
        return done(m_store->setOverlaySize(r.overlayId, r.width, r.height, &error), error);
    if (is(msg::kNewToken)) {
        const bool ok = m_store->newToken(r.overlayId, &error);
        if (ok) {
            // Ohne Token (Regel 12)
            const Overlay *o = m_store->overlay(r.overlayId);
            qInfo("Neuer Token für Overlay «%s» (%s): die alte Adresse gilt nicht mehr",
                  qPrintable(o->name), qPrintable(browserSourceLogPath(o->address)));
#if DSS_CORE_OVERLAY_SERVER
            if (m_overlayServer)
                m_overlayServer->tokenChanged(r.overlayId);
#endif
        }
        return done(ok, error);
    }
    if (is(msg::kSetOverlayOutput))
        return done(m_store->setOverlayOutput(r.overlayId, r.output, &error), error);

    if (is(msg::kAddTextSource)) {
        // Inhalt «Text», Standardschrift Be Vietnam Pro (Entscheid 4, E-11)
        const QUuid id = m_store->addTextSource(r.overlayId, QStringLiteral("Text"),
                                                imported ? file : defaultTextFontFile(), &error);
        if (!id.isNull()) {
            const Overlay *o = m_store->overlay(r.overlayId);
            addMediaFont(o->sources.at(sourceIndex(*o, id)).text.fontFile);
        }
        return done(!id.isNull(), error, id);
    }
    if (is(msg::kAddChatSource)) {
        // P16 G2: Be Vietnam Pro Regular und SemiBold kommen nach media/. Die Schriften sind klein
        // (unter 200 KiB), darum ohne den Thread des MediaImporter wie beim Overlay «Chat-Bot».
        const QUuid id = m_store->addChatSource(r.overlayId, defaultTextFontFile(),
                                                defaultChatNameFontFile(), &error);
        if (!id.isNull()) {
            const Overlay *o = m_store->overlay(r.overlayId);
            for (const QString &reference : sourceMediaReferences(o->sources.at(sourceIndex(*o, id))))
                addMediaFont(reference);
        }
        return done(!id.isNull(), error, id);
    }
    if (is(msg::kAddBackgroundSource)) {
        const QUuid id = m_store->addBackgroundSource(r.overlayId, &error);
        return done(!id.isNull(), error, id);
    }
    if (is(msg::kAddColorAreaSource)) { // P17 G2
        const QUuid id = m_store->addColorAreaSource(r.overlayId, &error);
        return done(!id.isNull(), error, id);
    }
    if (is(msg::kRemoveSource))
        return done(m_store->removeSource(r.overlayId, r.sourceId, &error), error);
    if (is(msg::kMoveSource))
        return done(m_store->moveSource(r.overlayId, r.sourceId, r.index, &error), error);
    if (is(msg::kUpdateSource))
        return done(m_store->updateSource(r.overlayId, r.sourceId, r.changes, &error), error);
    if (is(msg::kSetTextFont)) {
        int weight = r.weight.value_or(400);
        bool italic = r.italic.value_or(false);
        if (!r.weight || !r.italic) {
            // Eigene Datei: Gewicht und kursiv stehen in der Datei (fc-query).
            const QString path = validateMediaReference(file).isEmpty()
                                     ? m_store->mediaFilePath(file) : file;
            const QList<FontFace> faces = queryFontFiles({path}, FontOrigin::Media, &error);
            if (faces.isEmpty())
                return fail(err::kRejected, QStringLiteral("%1 ist keine lesbare Schriftdatei%2")
                                                .arg(QFileInfo(r.file).fileName(),
                                                     error.isEmpty() ? QString() : QStringLiteral(" (") + error + QLatin1Char(')')));
            weight = r.weight.value_or(faces.first().weight);
            italic = r.italic.value_or(faces.first().italic);
            error.clear();
        }
        QString reference;
        const bool ok = m_store->setTextFont(r.overlayId, r.sourceId, file, weight, italic, &error,
                                             &reference);
        if (ok)
            addMediaFont(reference);
        return done(ok, error);
    }
    if (is(msg::kReplaceImageFile))
        return done(m_store->replaceImageFile(r.overlayId, r.sourceId, file, &error), error);
    return fail(err::kUnknownType, QStringLiteral("Unbekannte Änderung «%1»").arg(type));
}

void CoreService::handleGetFonts(QLocalSocket *socket)
{
    if (m_fontsLoaded) {
        send(socket, dss::fontListMessage(m_fonts, m_fontError));
        return;
    }
    m_fontWaiters.append(socket);
    startFontLoading();
}

void CoreService::startFontLoading()
{
    if (m_fontLoader->isRunning())
        return;
    // Schriftdateien, die schon im Datenordner liegen, gehören zur Auswahl (Kopien eigener Dateien).
    QStringList files;
    QStringList references;
    const QString mediaDir = m_store->dataDir() + QStringLiteral("/media");
    for (const QString &file : dss::fontFilesIn(mediaDir)) {
        files.append(file);
        references.append(QStringLiteral("media/") + QFileInfo(file).fileName());
    }
    m_fontLoader->start(files, references);
}

void CoreService::onFontsLoaded(const QList<dss::FontFace> &faces, const QString &error)
{
    m_fonts = faces;
    m_fontError = error;
    m_fontsLoaded = true;
    if (!error.isEmpty())
        qWarning("Schriften: %s", qPrintable(error));
    qInfo("Schriften geladen: %lld Schnitte", static_cast<long long>(faces.size()));
    const QJsonObject message = dss::fontListMessage(m_fonts, m_fontError);
    if (m_broadcastFonts) {
        m_broadcastFonts = false;
        m_fontWaiters.clear();
        broadcast(message);
        return;
    }
    const QList<QPointer<QLocalSocket>> waiters = m_fontWaiters;
    m_fontWaiters.clear();
    for (const QPointer<QLocalSocket> &socket : waiters) {
        if (socket && m_clients.contains(socket.data()))
            send(socket.data(), message);
    }
}

void CoreService::addMediaFont(const QString &reference)
{
    // Ohne geladene Liste nichts zu tun: Die Kopie kommt beim Laden mit fc-query dazu.
    if (!m_fontsLoaded || reference.isEmpty() || dss::fontFaceForFile(m_fonts, reference))
        return;
    QString error;
    QList<dss::FontFace> faces = dss::queryFontFiles({m_store->mediaFilePath(reference)},
                                                     dss::FontOrigin::Media, &error);
    if (faces.isEmpty()) {
        qWarning("Schrift %s: %s", qPrintable(reference), qPrintable(error));
        return;
    }
    for (dss::FontFace &f : faces)
        f.file = reference;
    m_fonts.append(faces);
    dss::sortFontFaces(&m_fonts);
    broadcast(dss::fontListMessage(m_fonts, m_fontError));
}
