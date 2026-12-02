#include "coreclient.h"

#include <QDeadlineTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocalSocket>
#include <QProcess>
#include <QSet>
#include <QTimer>

namespace dss {

QString socketErrorText(QLocalSocket::LocalSocketError error)
{
    // Qt nennt ENOENT «Invalid name» und ECONNREFUSED «Connection refused»
    // (QLocalSocketPrivate::_q_connectToSocket und generateErrorString in
    // https://code.qt.io/cgit/qt/qtbase.git/tree/src/network/socket/qlocalsocket_unix.cpp?h=v6.8.2).
    switch (error) {
    case QLocalSocket::ServerNotFoundError:
        return QStringLiteral("keine Verbindung unter diesem Pfad");
    case QLocalSocket::ConnectionRefusedError:
        return QStringLiteral("Verbindung abgelehnt, Kern läuft nicht");
    case QLocalSocket::SocketAccessError:
        return QStringLiteral("kein Zugriff auf die Verbindung");
    case QLocalSocket::SocketTimeoutError:
        return QStringLiteral("Zeitüberschreitung");
    default:
        return QStringLiteral("Fehler %1").arg(int(error));
    }
}

CoreClient::CoreClient(const Options &options, QObject *parent)
    : QObject(parent)
    , m_options(options)
    , m_socket(new QLocalSocket(this))
    , m_reconnectTimer(new QTimer(this))
{
    // https://doc.qt.io/qt-6.8/qlocalsocket.html
    connect(m_socket, &QLocalSocket::connected, this, &CoreClient::onConnected);
    connect(m_socket, &QLocalSocket::disconnected, this, &CoreClient::onDisconnected);
    connect(m_socket, &QLocalSocket::errorOccurred, this, &CoreClient::onSocketError);
    connect(m_socket, &QLocalSocket::readyRead, this, &CoreClient::onReadyRead);
    m_reconnectTimer->setInterval(m_options.reconnectIntervalMs);
    connect(m_reconnectTimer, &QTimer::timeout, this, &CoreClient::tryConnect);
    for (Connection c : kAllConnections)
        m_connectionStates.insert(c, ConnectionState::Off);
}

CoreClient::~CoreClient()
{
    if (m_starter && m_starter->state() != QProcess::NotRunning) {
        // systemctl nicht als Waise zurücklassen; der Start-Auftrag bei systemd läuft weiter.
        m_starter->kill();
        m_starter->waitForFinished(1000);
    }
}

void CoreClient::start()
{
    m_stopped = false;
    setStatus(QStringLiteral("Verbindung zum Kern wird aufgebaut …"));
    m_reconnectTimer->start();
    tryConnect();
}

void CoreClient::stop()
{
    m_stopped = true;
    m_reconnectTimer->stop();
    m_socket->abort();
    if (m_connected) {
        setConnected(false);
        clearData();
    }
}

std::optional<Overlay> CoreClient::overlay(const QUuid &id) const
{
    const auto it = m_overlayCache.constFind(id);
    if (it == m_overlayCache.constEnd())
        return std::nullopt;
    return *it;
}

void CoreClient::requestOverlay(const QUuid &id)
{
    if (m_connected)
        send(overlayIdMessage(msg::kGetOverlay, id));
}

void CoreClient::requestMediaList()
{
    if (m_connected)
        send(simpleMessage(msg::kGetMediaList));
}

void CoreClient::requestOverlayList()
{
    if (m_connected)
        send(simpleMessage(msg::kGetOverlayList));
}

void CoreClient::requestFonts()
{
    if (m_connected)
        send(simpleMessage(msg::kGetFonts));
}

void CoreClient::requestSettings()
{
    if (m_connected)
        send(simpleMessage(msg::kGetSettings));
}

void CoreClient::subscribeEvents(const QStringList &filters)
{
    if (filters == m_eventFilters)
        return;
    m_eventFilters = filters;
    // Leer = abbestellen; sonst mit Verlauf, die Antwort ersetzt die Liste im Fenster.
    if (m_connected)
        send(subscribeEventsMessage({filters, !filters.isEmpty()}));
}

void CoreClient::requestBrowserSource(const QUuid &id)
{
    if (id == m_browserSourceWanted)
        return;
    m_browserSourceWanted = id;
    if (m_browserSource) {
        m_browserSource.reset();
        emit browserSourceChanged();
    }
    if (m_connected)
        send(getBrowserSourceMessage(id));
}

qint64 CoreClient::sendSettingsUpdate(SettingsUpdate update)
{
    if (!m_connected)
        return 0;
    update.requestId = m_nextRequestId++;
    m_settingsRequests.insert(update.requestId);
    send(settingsUpdateMessage(update));
    return update.requestId;
}

qint64 CoreClient::sendSettingsReset()
{
    if (!m_connected)
        return 0;
    const qint64 id = m_nextRequestId++;
    m_settingsRequests.insert(id);
    send(resetSettingsMessage(id));
    return id;
}

ObsSourceInfo CoreClient::obsSource(const QUuid &overlayId) const
{
    for (const ObsSourceInfo &s : m_obsSources) {
        if (s.overlayId == overlayId)
            return s;
    }
    return {overlayId, ObsSourceState::None, QString()};
}

qint64 CoreClient::sendObsCreateSource(const QUuid &overlayId, const QString &sceneUuid, const QString &name)
{
    if (!m_connected)
        return 0;
    const qint64 id = m_nextRequestId++;
    m_obsRequests.insert(id);
    send(obsCreateSourceMessage({id, overlayId, sceneUuid, name}));
    return id;
}

qint64 CoreClient::sendObsAddToScene(const QUuid &overlayId, const QString &sceneUuid)
{
    if (!m_connected)
        return 0;
    const qint64 id = m_nextRequestId++;
    m_obsRequests.insert(id);
    send(obsAddToSceneMessage({id, overlayId, sceneUuid, QString()}));
    return id;
}

qint64 CoreClient::sendTwitchAccountRequest(const char *type, const QString &account)
{
    if (!m_connected)
        return 0;
    const qint64 id = m_nextRequestId++;
    m_twitchRequests.insert(id);
    send(twitchAccountRequestMessage(type, {id, account}));
    return id;
}

qint64 CoreClient::sendYouTubeRequest(const char *type)
{
    if (!m_connected)
        return 0;
    const qint64 id = m_nextRequestId++;
    m_youtubeRequests.insert(id);
    send(youtubeRequestMessage(type, id));
    return id;
}

qint64 CoreClient::sendColorVoteRequest(const char *type)
{
    if (!m_connected)
        return 0;
    const qint64 id = m_nextRequestId++;
    m_colorVoteRequests.insert(id);
    send(colorVoteRequestMessage(type, id));
    return id;
}

qint64 CoreClient::callCamera(CameraCall call)
{
    if (!m_connected)
        return 0;
    call.requestId = m_nextRequestId++;
    m_cameraCalls.insert(call.requestId, call);
    send(cameraCallMessage(call));
    return call.requestId;
}

qint64 CoreClient::sendActionsEdit(const ActionsEdit &edit)
{
    if (!m_connected)
        return 0;
    const qint64 id = m_nextRequestId++;
    if (edit.type == QLatin1String(msg::kVariableSet) || edit.type == QLatin1String(msg::kVariableRemove))
        m_variableEdits.insert(id);
    send(actionsEditMessage(edit, id));
    return id;
}

void CoreClient::requestVariables()
{
    if (!m_connected)
        return;
    if (m_variablesRequest != 0) {
        m_variablesAgain = true;
        return;
    }
    sendGetVariables();
}

void CoreClient::sendGetVariables()
{
    m_variablesRequest = m_nextRequestId++;
    m_variablesAgain = false;
    send(actionsRequestMessage({m_variablesRequest, QString::fromLatin1(msg::kGetVariables), {}}));
}

// Antwort (variables oder Abweisung) auf die laufende get_variables: zurückgehaltene Anfrage schicken
void CoreClient::variablesRequestDone()
{
    m_variablesRequest = 0;
    if (m_variablesAgain)
        sendGetVariables();
}

// get_viewers für die Twitch-IDs aus variables(), die noch nicht erfragt wurden
void CoreClient::requestMissingViewers()
{
    if (!m_variables || !m_connected)
        return;
    QStringList ids;
    const auto note = [&](const QString &id) {
        if (!m_viewersAsked.contains(id)) {
            m_viewersAsked.insert(id);
            ids.append(id);
        }
    };
    for (auto it = m_variables->persisted.users.cbegin(); it != m_variables->persisted.users.cend(); ++it)
        note(it.key());
    for (auto it = m_variables->volatileUsers.cbegin(); it != m_variables->volatileUsers.cend(); ++it)
        note(it.key());
    if (ids.isEmpty())
        return;
    const qint64 id = m_nextRequestId++;
    m_viewersRequests.insert(id);
    send(actionsRequestMessage({id, QString::fromLatin1(msg::kGetViewers),
                                {{QStringLiteral("user_ids"), QJsonArray::fromStringList(ids)}}}));
}

LiveElements CoreClient::live(const QUuid &overlayId) const
{
    LiveElements elements = m_live.value(overlayId);
    const qint64 elapsed = m_liveReceived.isValid() ? m_liveReceived.elapsed() : 0;
    for (LiveElement &e : elements) {
        if (e.remainingMs >= 0)
            e.remainingMs = std::max<qint64>(0, e.remainingMs - elapsed);
    }
    return elements;
}

std::optional<ChatSourceInfo> CoreClient::chat(const QUuid &sourceId) const
{
    const auto it = m_chat.constFind(sourceId);
    if (it == m_chat.cend())
        return std::nullopt;
    ChatSourceInfo info = *it;
    const qint64 elapsed = m_chatReceived.isValid() ? m_chatReceived.elapsed() : 0;
    for (ChatMessageInfo &m : info.messages)
        m.ageMs += elapsed;
    return info;
}

QList<ChatSourceInfo> CoreClient::chatSources() const
{
    QList<ChatSourceInfo> result;
    for (auto it = m_chat.cbegin(); it != m_chat.cend(); ++it)
        result.append(*chat(it.key()));
    return result;
}

qint64 CoreClient::sendLiveReset(const QUuid &overlayId, const QList<QUuid> &sources)
{
    if (!m_connected)
        return 0;
    const qint64 id = m_nextRequestId++;
    send(liveResetMessage({id, overlayId, sources}));
    return id;
}

qint64 CoreClient::sendChange(ChangeRequest request, const QString &coalesceKey)
{
    if (!m_connected)
        return 0;
    if (!coalesceKey.isEmpty() && m_requestOfKey.contains(coalesceKey)) {
        m_heldChanges.insert(coalesceKey, request); // ersetzt eine ältere zurückgehaltene
        return -1;
    }
    return transmit(request, coalesceKey);
}

qint64 CoreClient::transmit(ChangeRequest request, const QString &coalesceKey)
{
    request.requestId = m_nextRequestId++;
    if (!coalesceKey.isEmpty()) {
        m_keyOfRequest.insert(request.requestId, coalesceKey);
        m_requestOfKey.insert(coalesceKey, request.requestId);
    }
    send(changeRequestMessage(request));
    // Änderungen, für die der Kern zuerst eine Datei übernimmt (P10-vor): Hinweis im Fenster.
    // Ein Verweis "media/…" (Schrift aus dem Datenordner) ist schon übernommen.
    // Seit P10b auch add_media, und Bild und Video aus der Medienliste sind schon übernommen.
    const bool imports = (request.type == QLatin1String(msg::kAddImageSource)
                          || request.type == QLatin1String(msg::kAddVideoSource)
                          || request.type == QLatin1String(msg::kReplaceImageFile)
                          || request.type == QLatin1String(msg::kSetTextFont)
                          || request.type == QLatin1String(msg::kAddMedia))
                         && !validateMediaReference(request.file).isEmpty();
    if (imports) {
        m_importNames.insert(request.requestId, QFileInfo(request.file).fileName());
        emit pendingImportsChanged();
    }
    return request.requestId;
}

QStringList CoreClient::pendingImports() const
{
    return m_importNames.values();
}

bool CoreClient::isChangePending(const QString &coalesceKey) const
{
    return m_requestOfKey.contains(coalesceKey) || m_heldChanges.contains(coalesceKey);
}

std::optional<QuitReply> CoreClient::requestQuit(int timeoutMs)
{
    if (!m_connected)
        return std::nullopt;
    m_quitReply.reset();
    send(simpleMessage(msg::kQuitRequest));
    const QDeadlineTimer deadline(timeoutMs);
    m_socket->waitForBytesWritten(int(deadline.remainingTime()));
    // waitForReadyRead löst readyRead aus, onReadyRead setzt m_quitReply.
    while (!m_quitReply && m_socket->state() == QLocalSocket::ConnectedState
           && !deadline.hasExpired()) {
        if (!m_socket->waitForReadyRead(int(deadline.remainingTime())))
            break;
    }
    const std::optional<QuitReply> reply = m_quitReply;
    stop();
    return reply;
}

void CoreClient::tryConnect()
{
    if (m_stopped || m_socket->state() != QLocalSocket::UnconnectedState)
        return;
    if (m_starter && m_starter->state() != QProcess::NotRunning)
        return;
    m_lines = LineSplitter();
    m_socket->connectToServer(m_options.socketPath);
}

void CoreClient::onConnected()
{
    // Beide Seiten begrüssen sich sofort; verbunden gilt erst nach der Begrüssung des Kerns.
    send(helloMessage({m_options.program, m_options.version, kProtocolVersion}));
}

void CoreClient::onDisconnected()
{
    const bool was = m_connected;
    if (was) {
        setConnected(false);
        clearData();
    }
    if (!m_stopped && was)
        setStatus(QStringLiteral("Verbindung zum Kern verloren, neuer Versuch alle %1 s")
                      .arg(m_options.reconnectIntervalMs / 1000.0));
}

void CoreClient::onSocketError()
{
    // Bei einem gescheiterten Verbindungsversuch meldet QLocalSocket den Fehler, solange der
    // Zustand noch «Connecting» ist; erst danach wechselt er auf «Unconnected» (Qt 6.8.2,
    // QLocalSocketPrivate::setErrorAndEmit in
    // https://code.qt.io/cgit/qt/qtbase.git/tree/src/network/socket/qlocalsocket_unix.cpp?h=v6.8.2).
    // Deshalb nur der Zustand «Connected» ausschliessen.
    if (m_stopped || m_connected || m_socket->state() == QLocalSocket::ConnectedState)
        return;
    // Verbindungsversuch gescheitert.
    if (m_options.startUnit && !m_unitStartTried) {
        startUnit();
        return;
    }
    if (!m_keepStartError && !m_wasConnected)
        setStatus(QStringLiteral("Kern nicht erreichbar (%1), neuer Versuch alle %2 s")
                      .arg(socketErrorText(m_socket->error()))
                      .arg(m_options.reconnectIntervalMs / 1000.0));
}

void CoreClient::startUnit()
{
    m_unitStartTried = true;
    setStatus(QStringLiteral("Kern-Dienst wird gestartet (%1) …").arg(m_options.unitName));
    m_starter = new QProcess(this);
    // Mit Type=notify kehrt «systemctl --user start» erst zurück, wenn der Kern bereit ist.
    // https://www.freedesktop.org/software/systemd/man/latest/systemctl.html
    connect(m_starter, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus status) {
        const QString stderrText = QString::fromLocal8Bit(m_starter->readAllStandardError()).trimmed();
        if (status == QProcess::NormalExit && exitCode == 0) {
            setStatus(QStringLiteral("Kern-Dienst gestartet, Verbindung wird aufgebaut …"));
            tryConnect();
            return;
        }
        m_keepStartError = true;
        setStatus(QStringLiteral("Kern-Dienst konnte nicht gestartet werden: %1")
                      .arg(stderrText.isEmpty()
                               ? QStringLiteral("systemctl endete mit Exit-Code %1").arg(exitCode)
                               : stderrText.section(QLatin1Char('\n'), 0, 0)));
    });
    connect(m_starter, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        m_keepStartError = true;
        setStatus(QStringLiteral("Kern-Dienst konnte nicht gestartet werden: systemctl nicht "
                                 "ausführbar (%1)").arg(m_starter->errorString()));
    });
    m_starter->start(QStringLiteral("systemctl"),
                     {QStringLiteral("--user"), QStringLiteral("start"), m_options.unitName});
}

void CoreClient::onReadyRead()
{
    m_lines.append(m_socket->readAll());
    QByteArray line;
    for (;;) {
        const LineSplitter::Result r = m_lines.next(&line);
        if (r == LineSplitter::Result::None)
            return;
        if (r == LineSplitter::Result::TooLong) {
            qWarning("Kern: Nachricht länger als %lld Byte, Verbindung getrennt",
                     static_cast<long long>(kMaxMessageBytes));
            m_socket->abort();
            return;
        }
        QJsonObject message;
        QString error;
        if (!decodeMessage(line, &message, &error)) {
            qWarning("Kern: ungültige Nachricht: %s", qPrintable(error));
            continue;
        }
        handleMessage(message);
        if (m_socket->state() != QLocalSocket::ConnectedState)
            return;
    }
}

void CoreClient::handleMessage(const QJsonObject &message)
{
    const QString type = messageType(message);
    QString error;
    if (type == QLatin1String(msg::kHello)) {
        Hello hello;
        if (!parseHello(message, &hello, &error)) {
            qWarning("Kern: Begrüssung ungültig: %s", qPrintable(error));
            m_socket->abort();
            return;
        }
        if (hello.protocolVersion != kProtocolVersion) {
            setStatus(QStringLiteral("Kern hat Schnittstelle Version %1, das Fenster kennt Version %2")
                          .arg(hello.protocolVersion).arg(kProtocolVersion));
            m_keepStartError = true;
            m_socket->abort();
            return;
        }
        m_coreHello = hello;
        m_keepStartError = false;
        m_wasConnected = true;
        setConnected(true);
        setStatus(QStringLiteral("Mit dem Kern verbunden (%1 %2)").arg(hello.program, hello.version));
        if (!m_browserSourceWanted.isNull())
            send(getBrowserSourceMessage(m_browserSourceWanted));
        // P13: Bestellung nach jeder neuen Verbindung wiederholen, mit Verlauf (Plan 1.5)
        if (!m_eventFilters.isEmpty())
            send(subscribeEventsMessage({m_eventFilters, true}));
        return;
    }
    if (!m_connected) {
        qWarning("Kern: Nachricht «%s» vor der Begrüssung, übergangen", qPrintable(type));
        return;
    }
    if (type == QLatin1String(msg::kOverlayList)) {
        OverlayListData list;
        if (!parseOverlayList(message, &list, &error)) {
            qWarning("Kern: overlay_list ungültig: %s", qPrintable(error));
            return;
        }
        m_list = list;
        // Overlays, die es nicht mehr gibt, auch aus dem Zwischenspeicher nehmen.
        QSet<QUuid> ids;
        for (const OverlaySummary &s : std::as_const(list.overlays))
            ids.insert(s.id);
        for (auto it = m_overlayCache.begin(); it != m_overlayCache.end();) {
            if (ids.contains(it.key()))
                ++it;
            else
                it = m_overlayCache.erase(it);
        }
        emit overlayListChanged();
    } else if (type == QLatin1String(msg::kOverlay) || type == QLatin1String(msg::kOverlayChanged)) {
        Overlay o;
        MediaSizes sizes;
        if (!parseOverlayMessage(message, &o, &sizes, &error)) {
            qWarning("Kern: %s ungültig: %s", qPrintable(type), qPrintable(error));
            return;
        }
        m_overlayCache.insert(o.id, o);
        // Dateien sind nach Inhalt benannt: Eine Grösse gilt für alle Overlays.
        m_mediaSizes.insert(sizes);
        // Eintrag der Liste nachführen (Name, Auflösung, Anzahl Quellen).
        bool listChanged = false;
        for (OverlaySummary &s : m_list.overlays) {
            if (s.id == o.id && !(s == summarizeOverlay(o))) {
                s = summarizeOverlay(o);
                listChanged = true;
            }
        }
        if (listChanged)
            emit overlayListChanged();
        emit overlayChanged(o.id);
    } else if (type == QLatin1String(msg::kOverlayRemoved)) {
        QUuid id;
        if (!parseOverlayId(message, &id, &error)) {
            qWarning("Kern: overlay_removed ungültig: %s", qPrintable(error));
            return;
        }
        m_overlayCache.remove(id);
        const qsizetype before = m_list.overlays.size();
        m_list.overlays.removeIf([&id](const OverlaySummary &s) { return s.id == id; });
        removeOverlayFromLayout(&m_list.layout, id);
        if (m_list.overlays.size() != before)
            emit overlayListChanged();
        emit overlayRemoved(id);
    } else if (type == QLatin1String(msg::kStats)) {
        SystemStats stats;
        if (!parseStats(message, &stats, &error)) {
            qWarning("Kern: stats ungültig: %s", qPrintable(error));
            return;
        }
        m_lastStats = stats;
        emit statsReceived(stats);
    } else if (type == QLatin1String(msg::kConnections)) {
        ConnectionStates states;
        if (!parseConnections(message, &states, &error)) {
            qWarning("Kern: connections ungültig: %s", qPrintable(error));
            return;
        }
        m_connectionStates = states;
        emit connectionStatesChanged();
    } else if (type == QLatin1String(msg::kQuitReply)) {
        QuitReply reply;
        if (!parseQuitReply(message, &reply, &error)) {
            qWarning("Kern: quit_reply ungültig: %s", qPrintable(error));
            return;
        }
        m_quitReply = reply;
        emit quitReplied(reply);
    } else if (type == QLatin1String(msg::kFontList)) {
        QList<FontFace> faces;
        QString fontError;
        if (!parseFontList(message, &faces, &fontError, &error)) {
            qWarning("Kern: font_list ungültig: %s", qPrintable(error));
            return;
        }
        m_fonts = faces;
        m_fontError = fontError;
        emit fontsChanged();
    } else if (type == QLatin1String(msg::kSettings)) {
        SettingsInfo info;
        if (!parseSettings(message, &info, &error)) {
            qWarning("Kern: settings ungültig: %s", qPrintable(error));
            return;
        }
        m_settings = info;
        emit settingsChanged();
    } else if (type == QLatin1String(msg::kMediaList)) {
        MediaListData data;
        if (!parseMediaList(message, &data, &error)) {
            qWarning("Kern: media_list ungültig: %s", qPrintable(error));
            return;
        }
        m_mediaList = data;
        emit mediaListChanged();
    } else if (type == QLatin1String(msg::kImportProgress)) {
        QList<ImportProgressData> imports;
        if (!parseImportProgress(message, &imports, &error)) {
            qWarning("Kern: import_progress ungültig: %s", qPrintable(error));
            return;
        }
        m_imports = imports;
        emit importProgressChanged();
    } else if (type == QLatin1String(msg::kServerStatus)) {
        ServerStatusInfo info;
        if (!parseServerStatus(message, &info, &error)) {
            qWarning("Kern: server_status ungültig: %s", qPrintable(error));
            return;
        }
        m_serverStatus = info;
        emit serverStatusChanged();
    } else if (type == QLatin1String(msg::kObsStatus)) {
        ObsStatusInfo info;
        if (!parseObsStatus(message, &info, &error)) {
            qWarning("Kern: obs_status ungültig: %s", qPrintable(error));
            return;
        }
        m_obsStatus = info;
        emit obsStatusChanged();
    } else if (type == QLatin1String(msg::kAudioOutputs)) {
        AudioOutputsInfo info;
        if (!parseAudioOutputs(message, &info, &error)) {
            qWarning("Kern: audio_outputs ungültig: %s", qPrintable(error));
            return;
        }
        m_audioOutputs = info;
        emit audioOutputsChanged();
    } else if (type == QLatin1String(msg::kTwitchStatus)) {
        TwitchStatusInfo info;
        if (!parseTwitchStatus(message, &info, &error)) {
            qWarning("Kern: twitch_status ungültig: %s", qPrintable(error));
            return;
        }
        m_twitchStatus = info;
        emit twitchStatusChanged();
    } else if (type == QLatin1String(msg::kYouTubeStatus)) { // P16 A12
        YouTubeStatusInfo info;
        if (!parseYouTubeStatus(message, &info, &error)) {
            qWarning("Kern: youtube_status ungültig: %s", qPrintable(error));
            return;
        }
        m_youtubeStatus = info;
        emit youtubeStatusChanged();
    } else if (type == QLatin1String(msg::kCameraService)) {
        CameraServiceInfo info;
        if (!parseCameraService(message, &info, &error)) {
            qWarning("Kern: camera_service ungültig: %s", qPrintable(error));
            return;
        }
        m_cameraService = info;
        emit cameraServiceChanged();
    } else if (type == QLatin1String(msg::kBackgroundFiles)) {
        // P16 B2
        BackgroundFilesInfo info;
        if (!parseBackgroundFiles(message, &info, &error)) {
            qWarning("Kern: background_files ungültig: %s", qPrintable(error));
            return;
        }
        m_backgroundFiles = info;
        emit backgroundFilesChanged();
    } else if (type == QLatin1String(msg::kColorVote)) {
        // P16 B6
        ColorVoteInfo info;
        if (!parseColorVoteMessage(message, &info, &error)) {
            qWarning("Kern: color_vote ungültig: %s", qPrintable(error));
            return;
        }
        m_colorVote = info;
        emit colorVoteChanged();
    } else if (type == QLatin1String(msg::kCameraEvent)) {
        CameraEventInfo event;
        if (!parseCameraEvent(message, &event, &error)) {
            qWarning("Kern: camera_event ungültig: %s", qPrintable(error));
            return;
        }
        emit cameraEventReceived(event);
    } else if (type == QLatin1String(msg::kCameraResult)) {
        CameraResult result;
        if (!parseCameraResult(message, &result, &error)) {
            qWarning("Kern: camera_result ungültig: %s", qPrintable(error));
            return;
        }
        const auto it = m_cameraCalls.find(result.requestId);
        if (it == m_cameraCalls.end())
            return;
        const CameraCall call = it.value();
        m_cameraCalls.erase(it);
        emit cameraResultReceived(call, result);
    } else if (type == QLatin1String(msg::kActionsStatus)) {
        ActionsStatus status;
        if (!parseActionsStatus(message, &status, &error)) {
            qWarning("Kern: actions_status ungültig: %s", qPrintable(error));
            return;
        }
        m_actionsStatus = status;
        emit actionsStatusChanged();
    } else if (type == QLatin1String(msg::kActionsConfig)) {
        ActionsConfigInfo info;
        if (!parseActionsConfig(message, &info, &error)) {
            qWarning("Kern: actions_config ungültig: %s", qPrintable(error));
            return;
        }
        m_actionsConfig = info;
        emit actionsConfigChanged();
    } else if (type == QLatin1String(msg::kActionRuns)) {
        QList<actions::RunRecord> runs;
        if (!parseActionRuns(message, &runs, &error)) {
            qWarning("Kern: action_runs ungültig: %s", qPrintable(error));
            return;
        }
        emit actionRunsReceived(runs);
    } else if (type == QLatin1String(msg::kVariables)) {
        VariablesInfo info;
        const bool parsed = parseVariablesMessage(message, &info, &error);
        if (m_variablesRequest != 0 && messageRequestId(message) == m_variablesRequest)
            variablesRequestDone();
        if (!parsed) {
            qWarning("Kern: variables ungültig: %s", qPrintable(error));
            return;
        }
        m_variables = info;
        emit variablesChanged();
        requestMissingViewers();
    } else if (type == QLatin1String(msg::kViewers)) {
        actions::ViewersData found;
        m_viewersRequests.remove(messageRequestId(message));
        if (!parseViewersMessage(message, &found, &error)) {
            qWarning("Kern: viewers ungültig: %s", qPrintable(error));
            return;
        }
        bool changed = false;
        for (auto it = found.viewers.cbegin(); it != found.viewers.cend(); ++it) {
            const auto known = m_viewers.viewers.constFind(it.key());
            if (known != m_viewers.viewers.cend() && *known == it.value())
                continue;
            m_viewers.viewers.insert(it.key(), it.value());
            changed = true;
        }
        if (changed)
            emit viewersChanged();
    } else if (type == QLatin1String(msg::kEventHistory)) {
        QList<events::Event> list;
        if (!parseEventHistory(message, &list, &error)) {
            qWarning("Kern: event_history ungültig: %s", qPrintable(error));
            return;
        }
        emit eventHistoryReceived(list);
    } else if (type == QLatin1String(msg::kEvent)) {
        events::Event event;
        if (!parseEventMessage(message, &event, &error)) {
            qWarning("Kern: event ungültig: %s", qPrintable(error));
            return;
        }
        emit eventReceived(event);
    } else if (type == QLatin1String(msg::kEventsDropped)) {
        qint64 count = 0;
        if (!parseEventsDropped(message, &count, &error)) {
            qWarning("Kern: events_dropped ungültig: %s", qPrintable(error));
            return;
        }
        emit eventsDropped(count);
    } else if (type == QLatin1String(msg::kObsSources)) {
        QList<ObsSourceInfo> sources;
        if (!parseObsSources(message, &sources, &error)) {
            qWarning("Kern: obs_sources ungültig: %s", qPrintable(error));
            return;
        }
        m_obsSources = sources;
        emit obsSourcesChanged();
    } else if (type == QLatin1String(msg::kBrowserSource)) {
        BrowserSourceInfo info;
        if (!parseBrowserSource(message, &info, &error)) {
            qWarning("Kern: browser_source ungültig: %s", qPrintable(error));
            return;
        }
        // Antwort auf eine frühere Anfrage (inzwischen anderes Overlay gewählt): übergehen.
        if (info.overlayId != m_browserSourceWanted)
            return;
        m_browserSource = info;
        emit browserSourceChanged();
    } else if (type == QLatin1String(msg::kChangeResult)) {
        ChangeResult result;
        if (!parseChangeResult(message, &result, &error)) {
            qWarning("Kern: change_result ungültig: %s", qPrintable(error));
            return;
        }
        if (m_settingsRequests.remove(result.requestId)) {
            emit settingsUpdateFinished(result);
            return;
        }
        if (m_obsRequests.remove(result.requestId)) {
            emit obsRequestFinished(result);
            return;
        }
        if (m_twitchRequests.remove(result.requestId)) {
            emit twitchRequestFinished(result);
            return;
        }
        if (m_youtubeRequests.remove(result.requestId)) {
            emit youtubeRequestFinished(result);
            return;
        }
        if (m_colorVoteRequests.remove(result.requestId)) {
            emit colorVoteRequestFinished(result);
            return;
        }
        // Abweisung eigener Abfragen (z. B. actions_unavailable): nicht ans Fenster, das sie nicht
        // geschickt hat; den Zustand zeigt actions_status.
        if (result.requestId != 0 && result.requestId == m_variablesRequest) {
            variablesRequestDone();
            return;
        }
        if (m_viewersRequests.remove(result.requestId))
            return;
        if (m_variableEdits.remove(result.requestId) && result.ok)
            requestVariables();
        const QString key = m_keyOfRequest.take(result.requestId);
        if (!key.isEmpty() && m_requestOfKey.value(key) == result.requestId) {
            m_requestOfKey.remove(key);
            // Die zuletzt zurückgehaltene Änderung zu diesem Schlüssel jetzt schicken.
            if (m_heldChanges.contains(key))
                transmit(m_heldChanges.take(key), key);
        }
        const bool imported = m_importNames.remove(result.requestId) > 0;
        emit changeFinished(result);
        if (imported)
            emit pendingImportsChanged();
    } else if (type == QLatin1String(msg::kOverlayLive)) {
        QList<OverlayLiveInfo> overlays;
        if (!parseOverlayLive(message, &overlays, &error)) {
            qWarning("Kern: overlay_live ungültig: %s", qPrintable(error));
            return;
        }
        m_live.clear();
        for (const OverlayLiveInfo &o : std::as_const(overlays))
            m_live.insert(o.overlayId, o.elements);
        m_liveReceived.start();
        emit liveChanged();
    } else if (type == QLatin1String(msg::kOverlayChat)) {
        // P16 A5: Stand aller Chat-Quellen
        QList<ChatSourceInfo> sources;
        if (!parseOverlayChat(message, &sources, &error)) {
            qWarning("Kern: overlay_chat ungültig: %s", qPrintable(error));
            return;
        }
        m_chat.clear();
        for (const ChatSourceInfo &s : std::as_const(sources))
            m_chat.insert(s.source, s);
        m_chatReceived.start();
        emit chatChanged();
    } else if (type == QLatin1String(msg::kError)) {
        ErrorInfo info;
        if (!parseError(message, &info, &error)) {
            qWarning("Kern: error ungültig: %s", qPrintable(error));
            return;
        }
        qWarning("Kern meldet Fehler %s: %s", qPrintable(info.code), qPrintable(info.message));
        emit errorReceived(info);
    } else {
        // Unbekannte Nachrichten übergehen (docs/08-kern-schnittstelle.md, «Ablauf»).
        qWarning("Kern: unbekannte Nachricht «%s», übergangen", qPrintable(type));
    }
}

void CoreClient::send(const QJsonObject &message)
{
    m_socket->write(encodeMessage(message));
}

void CoreClient::setConnected(bool connected)
{
    if (m_connected == connected)
        return;
    m_connected = connected;
    emit connectedChanged(connected);
}

void CoreClient::setStatus(const QString &text)
{
    if (m_statusText == text)
        return;
    m_statusText = text;
    emit statusTextChanged(text);
}

void CoreClient::clearData()
{
    m_coreHello = Hello();
    m_list = OverlayListData();
    m_overlayCache.clear();
    m_mediaSizes.clear();
    m_fonts.clear();
    m_fontError.clear();
    m_keyOfRequest.clear();
    m_requestOfKey.clear();
    m_heldChanges.clear();
    m_settingsRequests.clear();
    m_obsRequests.clear();
    m_twitchRequests.clear();
    m_youtubeRequests.clear();
    m_colorVoteRequests.clear();
    m_cameraCalls.clear();
    const bool hadImports = !m_importNames.isEmpty();
    m_importNames.clear();
    if (hadImports)
        emit pendingImportsChanged();
    m_lastStats.reset();
    const bool hadSettings = m_settings.has_value();
    m_settings.reset();
    if (hadSettings)
        emit settingsChanged();
    if (m_browserSource) {
        m_browserSource.reset();
        emit browserSourceChanged();
    }
    if (m_serverStatus) {
        m_serverStatus.reset();
        emit serverStatusChanged();
    }
    if (m_obsStatus) {
        m_obsStatus.reset();
        emit obsStatusChanged();
    }
    if (m_audioOutputs) {
        m_audioOutputs.reset();
        emit audioOutputsChanged();
    }
    if (m_twitchStatus) {
        m_twitchStatus.reset();
        emit twitchStatusChanged();
    }
    if (m_youtubeStatus) {
        m_youtubeStatus.reset();
        emit youtubeStatusChanged();
    }
    if (m_cameraService) {
        m_cameraService.reset();
        emit cameraServiceChanged();
    }
    if (m_backgroundFiles) {
        m_backgroundFiles.reset();
        emit backgroundFilesChanged();
    }
    if (m_colorVote) { // P16 B6
        m_colorVote.reset();
        emit colorVoteChanged();
    }
    if (m_actionsStatus) {
        m_actionsStatus.reset();
        emit actionsStatusChanged();
    }
    if (m_actionsConfig) {
        m_actionsConfig.reset();
        emit actionsConfigChanged();
    }
    m_variablesRequest = 0;
    m_variablesAgain = false;
    m_variableEdits.clear();
    m_viewersRequests.clear();
    m_viewersAsked.clear();
    if (m_variables) {
        m_variables.reset();
        emit variablesChanged();
    }
    if (!m_viewers.viewers.isEmpty()) {
        m_viewers = actions::ViewersData();
        emit viewersChanged();
    }
    if (!m_obsSources.isEmpty()) {
        m_obsSources.clear();
        emit obsSourcesChanged();
    }
    m_mediaList = MediaListData();
    emit mediaListChanged();
    if (!m_imports.isEmpty()) {
        m_imports.clear();
        emit importProgressChanged();
    }
    if (!m_live.isEmpty()) {
        m_live.clear();
        emit liveChanged();
    }
    if (!m_chat.isEmpty()) {
        m_chat.clear();
        emit chatChanged();
    }
    for (Connection c : kAllConnections)
        m_connectionStates.insert(c, ConnectionState::Off);
    emit overlayListChanged();
    emit connectionStatesChanged();
}

} // namespace dss
