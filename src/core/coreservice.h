#pragma once

#include "eventbus.h"
#include "fontcatalog.h"
#include "mediaimport.h"
#include "overlaystore.h"
#include "protocol.h"
#include "savescheduler.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>

#include <memory>
#include <optional>

class QLocalServer;
class QLocalSocket;
class QTimer;
class ActionService;
class ChatCore;
class YouTubeCore;
struct ColorCoreState; // P16 B6, colorcore.cpp

namespace dss {
class ActionSound;
class AudioOutput;
class Mixer;
class OverlayLiveState;
class OverlayServer;
class VideoAudio;
}
namespace dss::obs {
class ObsConnection;
class ObsSecretStore;
class ObsSources;
}
namespace dss::twitch {
class TwitchService;
}
namespace dss::camera {
class CameraServiceClient;
}

// Dienst des Kerns (P07, Teile C bis E): hält die Overlays aus dem Datenordner, nimmt
// Verbindungen von Fenstern über einen Unix-Socket an und verteilt Overlays, Leistungswerte
// und Zustände der Verbindungen. Seit P08 nimmt er Änderungen der Fenster an, prüft sie mit dem
// Modell, verteilt das Ergebnis an alle Fenster (K-02) und speichert zusammengefasst
// (SaveScheduler). Schnittstelle: docs/08-kern-schnittstelle.md.
class CoreService : public QObject
{
    Q_OBJECT

public:
    // Name in der Begrüssung, an dem der Kern Fenster erkennt (Beenden nur ohne andere Fenster).
    static constexpr char kWindowProgram[] = "dss-app";

    // settings: Einstellungen des Kerns (kern.ini, P10-vor); nullptr = keine (get_settings wird
    // dann mit einem Fehler beantwortet).
    CoreService(dss::OverlayStore *store, const QString &socketPath,
                dss::CoreSettingsStore *settings = nullptr, QObject *parent = nullptr);
    ~CoreService() override;

    enum class ListenResult { Ok, InUse, Failed };
    // Legt den Ordner des Sockets an (Rechte 0700) und nimmt Verbindungen an. InUse: Unter
    // diesem Pfad antwortet schon ein anderer Kern.
    ListenResult listen(QString *error);

    // Lädt den Datenordner neu (SIGHUP) und schickt jedes geänderte Overlay ganz an alle
    // Fenster (K-02), entfernte als overlay_removed, danach die neue Liste.
    void reload();

    int clientCount() const { return int(m_clients.size()); }

    // Ereignisfluss des Kerns (P13, Plan 1.1, Regel 14): Module veröffentlichen und abonnieren hier.
    // Fenster bekommen Ereignisse nur auf Bestellung (subscribe_events).
    dss::events::EventBus *eventBus() const { return m_events; }

    // Overlay-Server für die Browserquelle (P10, Schalter DSS_CORE_OVERLAY_SERVER): startet ihn
    // mit Port und Adresse aus den Einstellungen und hält ihn danach auf dem Stand (Änderungen,
    // neuer Token, neue Einstellungen). Ohne Aufruf: kein Server (server_status enabled false).
    void setOverlayServer(dss::OverlayServer *server);

    // Verbindung zu OBS (P10c, T-05). Alle connect zu ObsConnection stehen hier (Plan P10c, 1.5a);
    // Logik zu OBS gehört nach src/obs/. Verbindet sich mit den Werten aus den Einstellungen und hält
    // sie danach auf dem Stand. Ohne Aufruf: OBS bleibt «off».
    void setObsConnection(dss::obs::ObsConnection *connection, dss::obs::ObsSecretStore *secrets,
                          dss::obs::ObsSources *sources);

    // Aktionssystem (P14 b3, Schalter DSS_CORE_ACTIONS): Anfragen der Fenster gehen an actions,
    // seine Meldungen an alle Fenster. Ohne Aufruf: actions_status «unavailable», Anfragen werden
    // mit actions_unavailable beantwortet.
    void setActionService(ActionService *actions);
#if DSS_CORE_TWITCH
    // Anbindung an Twitch (P13, Plan 2.7, Schalter DSS_CORE_TWITCH): Werte aus kern.ini [twitch],
    // twitch_status und connections.twitch an alle, Anfragen twitch_login_start, twitch_login_cancel,
    // twitch_logout, Client Secret über update_settings. Ohne Aufruf: twitch_status mit enabled false.
    void setTwitchService(dss::twitch::TwitchService *twitch);
#endif
    // P17 B2 (colorcore.cpp), dss-core --vorfuehrung: Belohnungen der Farbwahl auf Twitch nie pausieren
    // oder freigeben (Plan P17 3.2). Vor setTwitchService aufrufen.
    void setColorVoteDemo(bool demo);
#if DSS_CORE_CAMERA
    // Anbindung an den Kamera-Dienst (P15 d2, Plan P15 7., Schalter DSS_CORE_CAMERA). Alle connect zu
    // CameraServiceClient stehen hier: Werte aus kern.ini [kamera-dienst], camera_service und
    // camera_event an alle, camera_call aus der festen Liste (cameraprotocol.h), Ereignisse
    // camera.state_changed und light.changed auf den Fluss. Ohne Aufruf: camera_service «unavailable».
    void setCameraService(dss::camera::CameraServiceClient *camera);
#endif

    // P16 A5: Chat-Quellen (chatcore.cpp): overlay_chat nach hello und bei jeder Änderung an alle;
    // Änderungen an den Overlays gehen an ChatCore. Ohne Aufruf: overlay_chat ohne Quellen.
    void setChatCore(ChatCore *chat);
#if DSS_CORE_YOUTUBE
    // P16 A12: Anbindung an YouTube (youtubecore.cpp, Schalter DSS_CORE_YOUTUBE): Werte aus kern.ini
    // [youtube], youtube_status und connections.youtube an alle, Anfragen youtube_login_start,
    // youtube_login_cancel, youtube_logout, Client Secret über update_settings. Ohne Aufruf:
    // youtube_status mit enabled false.
    void setYouTubeService(YouTubeCore *youtube);
#endif

#if DSS_CORE_AUDIO
    // Ton der Videos (P12b b3, Schalter DSS_CORE_AUDIO): Ausgang und Versatz aus den Einstellungen
    // ([ton-video]) an output und mixer, Liste der Ausgänge und Zustand als audio_outputs an alle.
    // Vor output->start() aufrufen; beide müssen länger leben als die Hauptschleife. Ohne Aufruf:
    // audio_outputs mit enabled false. P12b b4: Mit Overlay-Server gehen die Meldungen der Seiten
    // (…/clock) über VideoAudio an den Mischer; vor dem Ende von mixer stopAudio() aufrufen.
    void setAudioOutput(dss::AudioOutput *output, dss::Mixer *mixer);
    // P14 t: Töne des Chat-Bots über einen eigenen Ausgang (Zweck «aktionen», [ton-aktionen]) mit
    // eigenem Mischer; Zustand in audio_outputs.routes.aktionen. Wie setAudioOutput vor
    // output->start() aufrufen. Den Schritt «Ton abspielen» bindet Abschnitt c2 an actionSound().
    void setActionAudioOutput(dss::AudioOutput *output, dss::Mixer *mixer);
    dss::ActionSound *actionSound() const { return m_actionSound; }
#endif
    // P12b b4: Ton der Videos beenden (Decoder, Stellen im Mischer), solange Mischer und Ausgang
    // noch leben; nach der Hauptschleife. Ohne Ton nichts. P14 t: ebenso die Töne des Chat-Bots.
    void stopAudio();

    // P14 d: Laufzustand der Overlays (nur im Speicher). Den Schritt «Overlay-Element zeigen»
    // bindet Abschnitt c2 hier an.
    dss::OverlayLiveState *overlayLive() const { return m_live; }

    // P14 f2: mitgeliefertes Overlay «Chat-Bot» anlegen, wenn es fehlt (chatbotoverlay.h), und den
    // neuen Stand an alle Fenster schicken. Ruft das Aktionssystem nach dem Anlegen der
    // mitgelieferten Aktionen.
    void createChatBotOverlay();

    // Bricht laufende Übernahmen ab und wartet auf ihre Threads (P10-vor, Punkt 67; beim
    // Beenden). Rückgabe: Anzahl abgebrochener Übernahmen. Ohne Thread (Schalter
    // DSS_CORE_IMPORT_THREAD aus) immer 0.
    int stopImports();

    // Schreibt alle Änderungen, die noch nicht gespeichert sind (vor dem Beenden, vor dem Neu
    // laden). false mit Meldung, wenn etwas nicht gespeichert werden konnte.
    bool savePending(QString *error);

signals:
    // Ein Fenster hat um das Beenden gebeten und kein anderes Fenster ist verbunden.
    void quitRequested();

private:
    struct Client
    {
        dss::LineSplitter lines;
        bool greeted = false;
        dss::Hello hello;
        // Browserquelle (P10): Overlay aus get_browser_source und zuletzt geschickte Adresse
        QUuid browserSource;
        dss::BrowserSourceInfo browserSourceSent;
        // P13: bestellte Ereignisse (leer = keine), verworfene seit der letzten Meldung
        // (Gegendruck) und Ereignisse, die schon im geschickten Verlauf standen.
        QStringList eventTypes;
        qint64 droppedEvents = 0;
        QSet<QUuid> eventsInHistory;
    };

    void onNewConnection();
    void onReadyRead(QLocalSocket *socket);
    void onDisconnected(QLocalSocket *socket);
    void handleMessage(QLocalSocket *socket, Client &client, const QJsonObject &message);
    void send(QLocalSocket *socket, const QJsonObject &message);
    void sendError(QLocalSocket *socket, const char *code, const QString &text,
                   const QString &request);
    void broadcast(const QJsonObject &message);
    void sampleStats();
    QList<dss::OverlaySummary> summaries() const;
    QJsonObject listMessage() const;
    // Schickt jedes neue oder geänderte Overlay ganz (overlay_changed), entfernte als
    // overlay_removed und, wenn sich die Liste geändert hat, overlay_list an alle.
    // Gibt die Zahl der geänderten und entfernten Overlays zurück.
    std::pair<int, int> broadcastDifferences(const QList<dss::Overlay> &before,
                                             const QJsonObject &listBefore);
    void handleChange(QLocalSocket *socket, const QJsonObject &message);
    // Datei, die vor der Änderung schon übernommen wurde (P10-vor, Punkt 67).
    struct ImportedFile
    {
        QString reference;  // "media/…"
        QString sourceName; // ursprünglicher Dateiname (Name neuer Bild- und Videoquellen)
        QString warning = {}; // P10b: Hinweis zum Videoformat (Punkt 81)
    };
    // Prüft die Kennungen (Overlay, Quelle, Ordner); bei einem Fehler das Ergebnis.
    std::optional<dss::ChangeResult> checkIds(const dss::ChangeRequest &request) const;
    dss::ChangeResult applyChange(const dss::ChangeRequest &request,
                                  const ImportedFile *imported = nullptr);
    // Wendet die Änderung an, schickt die Unterschiede an alle und change_result an socket
    // (nullptr bzw. getrennt: keine Antwort).
    void finishChange(QLocalSocket *socket, const dss::ChangeRequest &request,
                      const ImportedFile *imported);
    // Datei, die die Änderung zuerst übernehmen muss, und wofür; leer, wenn keine.
    QString fileToImport(const dss::ChangeRequest &request, dss::MediaUse *use) const;
    void onImportFinished(quint64 job, const dss::MediaImportResult &result);
    // P10b: Medienliste (E-28) und Stand der Übernahmen (Punkt 73)
    dss::MediaListData mediaListData() const;
    // Schickt media_list an alle, wenn sie sich seit der letzten geändert hat.
    void broadcastMediaListIfChanged();
    void broadcastImportProgress();
    dss::ChangeResult cancelImport(const dss::ChangeRequest &request);
    // Abgebrochene Übernahmen, deren Kopie schon fertig war: löschen, sobald keine Übernahme mehr
    // läuft (eine andere könnte denselben Inhalt gerade gefunden haben) und nichts sie nutzt.
    void removeCanceledCopies();
    // Adresse der Browserquelle (P10): mit Token, nur an Verbindungen, die danach fragen.
    dss::BrowserSourceInfo browserSourceInfo(const QUuid &overlayId) const;
    // Schickt jeder fragenden Verbindung die Adresse neu, wenn sie sich geändert hat.
    void updateBrowserSources();
    QJsonObject serverStatusMessage() const;
    // P12b: Seite mit Kennung verbunden: OBS fragen, ob ihre Quelle im Programm ist, und der Seite
    // «obs_active» schicken (Rückfall beim Laden einer schon aktiven Quelle, M3).
    void onPageOpened(const QUuid &overlayId, const QString &page);
    // P14 d: overlay_live_set bzw. overlay_live_reset, Antwort change_result
    void handleLiveRequest(QLocalSocket *socket, const QJsonObject &message, bool reset);
    void onLiveChanged(const QUuid &overlayId);
    // Einstellungen (P10-vor)
    QJsonObject settingsMessage() const;
    void handleSettingsUpdate(QLocalSocket *socket, const QJsonObject &message);
    // P13: nach dem Passwort von OBS das Client Secret von Twitch ablegen, dann finishSettingsUpdate.
    void writeTwitchSecret(QLocalSocket *socket, const dss::SettingsUpdate &update, bool passwordChanged);
    // P10c: zweiter Teil von handleSettingsUpdate, wenn das Passwort geschrieben ist. secretChanged
    // (P13): Client Secret von Twitch gespeichert oder gelöscht.
    void finishSettingsUpdate(QLocalSocket *socket, const dss::SettingsUpdate &update, bool passwordChanged,
                              bool secretChanged = false);
    // P13: Twitch
    void applyTwitchSettings();
    QJsonObject twitchStatusMessage() const;
    void onTwitchChanged();
    void handleTwitchRequest(QLocalSocket *socket, const QJsonObject &message);
    void handleSettingsReset(QLocalSocket *socket, const QJsonObject &message);
    // P16 A12: YouTube (youtubecore.cpp). writeYouTubeSecret: nach dem Secret von Twitch das von
    // Google ablegen, dann finishSettingsUpdate.
    void applyYouTubeSettings();
    QJsonObject youtubeStatusMessage() const;
    void onYouTubeChanged();
    void handleYouTubeRequest(QLocalSocket *socket, const QJsonObject &message);
    bool youtubeClientSecretSet() const;
    void writeYouTubeSecret(QLocalSocket *socket, const dss::SettingsUpdate &update, bool passwordChanged,
                            bool secretChanged);
    // P15 d2: Kamera-Dienst
    void applyCameraSettings();
    QJsonObject cameraServiceMessage() const;
    QJsonObject overlayChatMessage() const; // P16 A5, chatcore.cpp
    void onCameraChanged();
    void onCameraEvent(const QString &name, const QJsonObject &data);
    void handleCameraCall(QLocalSocket *socket, const QJsonObject &message);
    // P10c: Werte aus den Einstellungen an die Verbindung zu OBS.
    void applyObsSettings(bool passwordChanged = false);
    QJsonObject obsStatusMessage() const;
    // P16 B2 (colorcore.cpp): Bilder des Hintergrunds prüfen, background_files, an den Server geben
    void setupBackgroundFiles();
    QJsonObject backgroundFilesMessage() const;
    void connectBackgroundFiles();
    // P16 B6 (colorcore.cpp): Farbwahl mit Kanalpunkten. setupColorVote liest farbwahl.json und hört
    // auf twitch.reward_redeemed; colorVoteMessage für hello; handleColorVoteRequest für
    // color_vote_reset und color_rewards_create; applyColorVoteSettings nach jeder Änderung der
    // Einstellungen ([farbwahl]); connectColorVoteTwitch in setTwitchService (Nachholen beim Anmelden).
    void setupColorVote();
    QJsonObject colorVoteMessage() const;
    void handleColorVoteRequest(QLocalSocket *socket, const QJsonObject &message);
    void applyColorVoteSettings();
    void connectColorVoteTwitch();
    bool saveColorVote(QString *error);
    void onColorRedeemed(const dss::events::Event &event);
    // Neu rechnen (Einlösung, Takt, Zurücksetzen): neues Ziel beginnt einen Übergang; color_vote an
    // alle, wenn sich etwas geändert hat, «event: hue» an die Seiten bei neuem Ziel.
    void recalcColorVote(bool force = false);
    QJsonObject hueData() const;
    void onColorTwitchChanged();
    void syncColorRewards();
    void catchUpRedemptions();
    void createColorRewards(QLocalSocket *socket, qint64 requestId);
    void fulfillColorRedemption(const QString &rewardId, const QString &redemptionId);
    void onObsChanged();
    // P10c, E-29: Quellen in OBS. Antwort als change_result, sobald OBS geantwortet hat.
    QJsonObject obsSourcesMessage() const;
    void handleObsSourceRequest(QLocalSocket *socket, const QJsonObject &message, bool create);
    // P12b b3: Ausgänge für den Ton. applyAudioSettings gibt Ausgang und Versatz aus den
    // Einstellungen weiter; onAudioChanged schickt audio_outputs an alle, wenn sich etwas geändert hat.
    QJsonObject audioOutputsMessage() const;
    void applyAudioSettings();
    void onAudioChanged();
    // Sollzustand aller Overlays an ObsSources, an denselben Stellen wie updateBrowserSources.
    void updateObsSources();
    // Einstellungen geändert: settings an alle, Adressen der Browserquellen, Server neu.
    void settingsApplied();
    void onSaveRequested();
    // Schriften (Teil F): beim ersten get_fonts geladen, danach aus dem Zwischenspeicher.
    void handleGetFonts(QLocalSocket *socket);
    void startFontLoading();
    void onFontsLoaded(const QList<dss::FontFace> &faces, const QString &error);
    // Nach dem Kopieren einer Schriftdatei: Schnitt der neuen Kopie in die Liste aufnehmen und
    // die Liste an alle schicken.
    void addMediaFont(const QString &reference);
    // P13: Ereignisse an die Fenster (nur auf Bestellung, Gegendruck kEventBacklogBytes)
    void handleSubscribeEvents(QLocalSocket *socket, Client &client, const QJsonObject &message);
    void onEvent(const dss::events::Event &event);
    // Meldet verworfene Ereignisse, sobald die Verbindung wieder liest.
    void reportDroppedEvents(QLocalSocket *socket);

    dss::OverlayStore *m_store;
    QString m_socketPath;
    dss::CoreSettingsStore *m_settings = nullptr;
    dss::OverlayServer *m_overlayServer = nullptr;
    dss::BackgroundFileWatcher *m_backgroundFiles = nullptr; // P16 B2
    std::shared_ptr<ColorCoreState> m_color;                 // P16 B6 (colorcore.cpp)
    dss::OverlayLiveState *m_live = nullptr; // P14 d
    ChatCore *m_chat = nullptr;              // P16 A5
    dss::obs::ObsConnection *m_obs = nullptr;
    dss::obs::ObsSecretStore *m_obsSecrets = nullptr;
    dss::obs::ObsSources *m_obsSources = nullptr;
    dss::twitch::TwitchService *m_twitch = nullptr; // P13; nullptr ohne DSS_CORE_TWITCH
    QJsonObject m_lastTwitchStatus;
    YouTubeCore *m_youtube = nullptr; // P16 A12; nullptr ohne DSS_CORE_YOUTUBE
    QJsonObject m_lastYouTubeStatus;
    // P15 d2: nullptr ohne DSS_CORE_CAMERA; zuletzt verteilter Stand und zuletzt auf den Fluss
    // gegebene Listen (nur bei einer Änderung ein neues Ereignis)
    dss::camera::CameraServiceClient *m_camera = nullptr;
    QJsonObject m_lastCameraService;
    QJsonValue m_lastCameraList;
    QJsonValue m_lastLightList;
    dss::AudioOutput *m_audioOutput = nullptr; // P12b b3; nullptr ohne DSS_CORE_AUDIO
    dss::Mixer *m_mixer = nullptr;
    // P14 t: Ausgang, Mischer und Töne des Chat-Bots; nullptr ohne DSS_CORE_AUDIO
    dss::AudioOutput *m_actionOutput = nullptr;
    dss::Mixer *m_actionMixer = nullptr;
    dss::ActionSound *m_actionSound = nullptr;
    // P12b b4: Meldungen der Seiten an den Mischer; nullptr ohne Ton oder ohne Overlay-Server
    dss::VideoAudio *m_videoAudio = nullptr;
    void connectVideoAudio();
    QJsonObject m_lastAudioOutputs;
    QLocalServer *m_server = nullptr;
    QHash<QLocalSocket *, Client> m_clients;
    QTimer *m_statsTimer = nullptr;
    QElapsedTimer m_sinceLastSample;
    dss::StatsSampler m_sampler;
    std::optional<dss::SystemStats> m_lastStats;
    dss::ConnectionStates m_connectionStates;
    dss::SaveScheduler *m_saver = nullptr;
    dss::FontCatalogLoader *m_fontLoader = nullptr;
    bool m_fontsLoaded = false;
    bool m_broadcastFonts = false; // nach dem Laden an alle (Neu laden des Datenordners)
    QList<dss::FontFace> m_fonts;
    QString m_fontError;
    QList<QPointer<QLocalSocket>> m_fontWaiters;
    // Übernehmen im eigenen Thread (P10-vor, Punkt 67); nullptr ohne DSS_CORE_IMPORT_THREAD.
    dss::MediaImporter *m_importer = nullptr;
    struct PendingImport
    {
        QPointer<QLocalSocket> socket;
        dss::ChangeRequest request;
        QString file;
        QElapsedTimer timer; // seit Beginn des Übernehmens (Protokoll)
        bool canceled = false; // P10b: vom Nutzer abgebrochen
    };
    QHash<quint64, PendingImport> m_imports;
    QTimer *m_progressTimer = nullptr;
    QJsonObject m_lastProgress;
    QJsonObject m_lastMediaList;
    QSet<QString> m_canceledCopies;
    // P10b, Punkt 85: leere Adresse im Heimnetz alle 2 s aus der Standardroute
    dss::HomeAddressWatcher *m_addressWatcher = nullptr;
    // P13: Ereignisfluss; Abo des Kerns für die Fenster; zuletzt an die Fenster verteiltes
    // Ereignis (Verlauf ohne Doppel, handleSubscribeEvents)
    dss::events::EventBus *m_events = nullptr;
    dss::events::Subscription m_windowEvents;
    QUuid m_lastDeliveredEvent;
    // P14 b3: Aktionssystem; lebt in main.cpp kürzer als dieser Dienst
    QPointer<ActionService> m_actions;
    void handleActionsRequest(QLocalSocket *socket, const QJsonObject &message);
};
