#pragma once

#include "actionclock.h"
#include "actionengine.h"
#include "actionmodel.h"
#include "actionprotocol.h"
#include "actionservices.h"
#include "chatoutbox.h"
#include "eventbus.h"
#include "triggerdispatcher.h"
#include "variables.h"
#include "viewerdata.h"

#include <QJsonObject>
#include <QObject>
#include <QString>

#include <functional>
#include <memory>
#include <optional>

class QLocalSocket;
class QTimer;

namespace dss {
class ActionSound;
class OverlayLiveState;
class SaveScheduler;
}

// Aktionssystem im Kern (P14 b3, Plan 3 und 5, Schalter DSS_CORE_ACTIONS): hält aktionen.json,
// variablen.json, zuschauer.json und zitate.json, startet Läufe aus den Ereignissen des Flusses,
// aus Befehlen und Zeitnachrichten, und beantwortet die Anfragen der Fenster (actionprotocol.h).
// CoreService reicht nur weiter; alle connect zum Aktionssystem stehen hier.
//
// - Speichert sofort: jede Änderung schreibt aktionen.json atomar (QSaveFile). Eine ungültige
//   Datei wird nie überschrieben; der Bot bleibt dann aus, Änderungen werden abgewiesen (Plan 2.11).
//   Variablen und Zuschauer schreibt der Kern zusammengefasst (SaveScheduler), Zitate sofort.
// - Stumm (Plan 3.4): Antwortet unter inUseSocket ein Kern (hello von dss-core), startet dieser
//   Kern keine Läufe aus Ereignissen, Befehlen und Zeitnachrichten; Probeläufe gehen weiter.
// - Journal (Plan 3.5): nur Name der Aktion, Ergebnis und Fehler, keine Chat-Texte und keine Namen
//   von Zuschauern.
// - Chat senden (c1a): ChatOutbox über Options::chatTransport (Kern mit Twitch); Ergebnis als
//   twitch.chat_sent und twitch.chat_dropped auf dem Fluss. Eigene Nachrichten gelten bei den
//   Auslösern als «intern» (Plan 4.1), broadcasterId kommt vom eigenen Kanal.
// - Benutzerinfo, Shoutout und Ansage (c1b) über Options::twitchApi, ohne «Twitch nicht verbunden».
//   Eine gefundene Benutzerinfo führt zuschauer.json nach (Login, Anzeigename, Plan 4.8).
// - Ton abspielen (c2, Plan 4.3) über Options::actionSound (Zweck «aktionen»); mit wait meldet der
//   Schritt erst am Ende des Tons. Ohne DSS_CORE_AUDIO «ohne Ton gebaut».
// - Overlay-Element zeigen/verstecken (c2, Plan 4.4) über Options::overlayLive, derselbe Weg wie
//   overlay_live_set: nur im Speicher, nie in die Overlay-Datei. Übergang «fade» wirkt in P14-1
//   wie «none» (Hinweis im Lauf). OBS ist «nicht verfügbar» (P14-2).
// - Kamera-Position und Licht-Preset (P15 f1) über Options::camera (CameraActions). Stumm wie alle
//   Schritte: Ein stummer Kern startet keine Läufe ausser Probeläufen, die beide Schritte nicht
//   echt ausführen.
class ActionService : public QObject
{
    Q_OBJECT

public:
    struct Options
    {
        QString dataDir;
        // Verbindung des Kerns der Version im Einsatz; leer = nicht prüfen (Version im Einsatz)
        QString inUseSocket;
        int probeIntervalMs = 2000;
        // dss-core --testereignisse: test_event legt Ereignisse auf den Fluss (nur Tests)
        bool testEvents = false;
        // P16 A9, dss-core --vorfuehrung: demo_event legt Ereignisse mit der Marke demo auf den
        // Fluss, get_demo_emotes nennt Emote-Namen über demoEmotes (leer = keine)
        bool demoEvents = false;
        std::function<QStringList()> demoEmotes;
        // c1a: Senden in den Chat; nullptr = Twitch nicht eingebaut. Lebt länger als der Dienst.
        dss::actions::ChatTransport *chatTransport = nullptr;
        // c1b: Benutzerinfo, Shoutout, Ansage; nullptr = Twitch nicht eingebaut. Lebt länger als der Dienst.
        dss::actions::TwitchApi *twitchApi = nullptr;
        // Twitch-ID des eigenen Kanals (geteilter Chat, Kanal darf Befehle immer); leer = unbekannt
        std::function<QString()> broadcasterId;
        // c2: Töne des Chat-Bots; erst nach dem Dienst angelegt, darum beim Abspielen geholt. Nur
        // mit DSS_CORE_AUDIO gesetzt; nullptr = nicht verfügbar.
        std::function<dss::ActionSound *()> actionSound;
        // c2: Laufzustand der Overlays; nullptr = nicht verfügbar. Lebt länger als der Dienst.
        dss::OverlayLiveState *overlayLive = nullptr;
        // P15 f1: Kamera-Position und Licht-Preset; nullptr = Kern ohne Kamera-Dienst gebaut
        // (Schritt «nicht verfügbar»). Lebt länger als der Dienst.
        dss::actions::CameraControl *camera = nullptr;
        // f2: nach dem Anlegen der mitgelieferten Aktionen (aktionen.json fehlte); der Kern legt
        // dann das Overlay «Chat-Bot» an, wenn es fehlt. Leer = nichts.
        std::function<void()> templateCreated;
    };

    ActionService(dss::events::EventBus *bus, const Options &options, QObject *parent = nullptr);
    ~ActionService() override;

    // Liest die Dateien (beim Start und beim Neu laden mit SIGHUP) und schickt den Stand an alle.
    void load();
    // Schreibt Variablen und Zuschauer, die noch nicht gespeichert sind.
    bool savePending(QString *error);

    // Nach hello an das neue Fenster
    QList<QJsonObject> helloMessages() const;
    // Anfrage eines Fensters (isActionsRequestType); reply schickt an dieses Fenster.
    void handleRequest(const QJsonObject &message, const std::function<void(const QJsonObject &)> &reply);

    bool isMuted() const { return m_muted; }
    // Anmeldung bei Twitch geändert: Konten «kann senden» in actions_status nachführen.
    void accountsChanged() { broadcastStatusIfChanged(); }

signals:
    // An alle Fenster
    void broadcastRequested(const QJsonObject &message);

private:
    class TwitchForward;
    class SoundForward;
    class OverlayForward;

    using Reply = std::function<void(const QJsonObject &)>;
    void handleEdit(const dss::ActionsRequest &request, const Reply &reply);
    void cancelRunsAfterEdit(const dss::actions::ActionsConfig &previous);
    void handleVariableEdit(const dss::ActionsRequest &request, const Reply &reply);
    void handleQuoteEdit(const dss::ActionsRequest &request, const Reply &reply);
    void handleQueueControl(const dss::ActionsRequest &request, const Reply &reply);
    void handleTest(const dss::ActionsRequest &request, const Reply &reply);
    void handleChatSend(const dss::ActionsRequest &request, const Reply &reply);
    void handleTestEvent(const dss::ActionsRequest &request, const Reply &reply); // auch demo_event
    void handleViewerImport(const dss::ActionsRequest &request, const Reply &reply);

    void onEvent(const dss::events::Event &event);
    void onRunStarted(const dss::actions::RunRecord &record);
    void onRunChanged(const dss::actions::RunRecord &record);
    void onRunFinished(const dss::actions::RunRecord &record);
    void publishRun(const char *type, const dss::actions::RunRecord &record);
    void publishChat(const dss::actions::ChatOutcome &outcome);
    // zuschauer.json nachführen (nicht bei ungültiger Datei); save: Speichern anstossen
    void noteViewer(const QString &userId, const QString &login, const QString &displayName, bool save = true);

    // aktionen.json atomar schreiben
    bool writeConfig(const dss::actions::ActionsConfig &config, QString *error);
    void applyConfig();
    QString filePath(const char *name) const;

    dss::ActionsStatus status() const;
    QJsonObject configMessage() const;
    // actions_status an alle, wenn er sich geändert hat
    void broadcastStatusIfChanged();
    void noteVariablesChanged();

    void probeInUse();
    void setMuted(bool muted);

    dss::events::EventBus *m_bus;
    Options m_options;
    dss::actions::SystemActionClock m_clock;
    dss::actions::VariableStore m_variables;
    std::unique_ptr<dss::actions::ActionEngine> m_engine;
    std::unique_ptr<dss::actions::TriggerDispatcher> m_dispatcher;
    std::unique_ptr<dss::actions::ChatOutbox> m_chat;
    std::unique_ptr<TwitchForward> m_twitch;
    std::unique_ptr<SoundForward> m_sound;
    std::unique_ptr<OverlayForward> m_overlay;
    dss::events::Subscription m_subscription;

    dss::actions::ActionsConfig m_config;
    QString m_configError;    // aktionen.json ungültig
    QString m_variablesError; // variablen.json ungültig: nicht überschreiben
    QString m_viewersError;
    QString m_quotesError;
    dss::actions::ViewersData m_viewers;
    dss::actions::QuotesData m_quotes;
    bool m_viewersChanged = false;
    dss::SaveScheduler *m_saver = nullptr;

    bool m_muted = false;
    QTimer *m_probeTimer = nullptr;
    QLocalSocket *m_probe = nullptr;
    QJsonObject m_lastStatus;
};
