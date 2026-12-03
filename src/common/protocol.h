#pragma once

#include "backgroundfiles.h"
#include "connectionstate.h"
#include "coresettings.h"
#include "event.h"
#include "fontcatalog.h"
#include "medialibrary.h"
#include "overlay.h"
#include "overlaylist.h"
#include "systemstats.h"

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QUuid>

#include <optional>

// Schnittstelle zwischen Kern und Fenster (P07, Teil D; Änderungen seit P08, Teil A): JSON, eine
// Nachricht pro Zeile.
// Vollständige Beschreibung: docs/08-kern-schnittstelle.md. Hier steht nur das Umwandeln von
// Nachrichten in Daten und zurück, ohne Verbindung und ohne Qt Gui (CLAUDE.md Regel 9).
// Der Token eines Overlays steht nur in browser_source (seit Version 7, P10), und nur an die
// Verbindung, die mit get_browser_source danach fragt; nie im Protokoll (CLAUDE.md Regel 12).

namespace dss {

// Version der Schnittstelle; steht in der Begrüssung beider Seiten. 2 seit P08: Änderungen vom
// Fenster an den Kern, overlay_list mit Ordnern in der Reihenfolge der Liste. 3 seit P09: Overlays
// im Format 2 der Overlay-Datei (video.hold_at_end), set_overlay_size
// 4 seit P09b: Overlays im Format 3 (flip_horizontal, flip_vertical); overlay und
//   overlay_changed mit media_sizes (Originalgrösse der Dateien)
// 5 seit P10-vor: Einstellungen des Kerns (get_settings, settings, update_settings)
// 6 seit P10: Overlays im Format 4 (output, E-24), overlay_list mit output, Änderung
//   set_overlay_output
// 7 seit P10: Neuer Token (new_token), Adresse der Browserquelle (get_browser_source,
//   browser_source)
// 8 seit P10: Zustand des Overlay-Servers (server_status)
// 9 seit P10: ungültige kern.ini zurücksetzen (reset_settings, Punkt 77)
// 10 seit P10b: Medienliste (get_media_list, media_list, import_progress), Änderungen der
//   Medien (add_media, rename_media, …, cancel_import), add_image_source und add_video_source
//   mit Lage (center_x, center_y, insert_index), Codes canceled und in_use
// 11 seit P10c: Verbindung zu OBS (obs_status, obs_sources, obs_create_source, obs_add_to_scene,
//   settings und update_settings mit obs_*, Codes obs_*)
// 12 seit P12b b3: Ton (audio_outputs; settings mit audio_routes, audio_offset_min_ms,
//   audio_offset_max_ms; update_settings mit audio_routes)
// 13 seit P12b b5: Overlays im Format 5 (video.volume, video.muted), changes.video.volume und
//   changes.video.muted
// 14 seit P13: Ereignisfluss (subscribe_events, event_history, event, events_dropped)
// 15 seit P14 b3: Aktionssystem (actions_config, actions_status, Änderungen und Läufe;
//   Nachrichten in actionprotocol.h), Ereignisse actions.run_*
// 16 seit P14 t: media_list mit kind "audio" und duration_ms; seit P14 d overlay_live,
//   overlay_live_set, overlay_live_reset (overlaylive.h)
// 17 seit P14 z1b: Zuschauer-Import viewer_import und viewer_import_result (actionprotocol.h)
// 18 seit P14 e2-2: Chat senden aus dem Fenster (chat_send, actionprotocol.h)
// 19 seit P15 d2: Kamera-Dienst (camera_service, camera_event, camera_call, camera_result in
//   cameraprotocol.h; settings und update_settings mit camera_*)
// 20 seit P16 G2: Overlays im Format 6 (Arten chat und background), add_chat_source und
//   add_background_source
// 21 seit P16 A5: Chat-Quelle (overlay_chat); seit A8 changes.chat in update_source; seit A12
//   YouTube (youtube_status, youtube_login_start, youtube_login_cancel, youtube_logout; settings und
//   update_settings mit youtube_*)
// 22 seit P16 B2: Bilder des Hintergrunds (background_files); Spur B setzt gleich 22 (Plan P16, 3.1);
//   seit B6 color_vote, seit B7 changes.background in update_source
// 23 seit P17 G2: Overlays im Format 7 (Art color_area, chat.newest_at), add_color_area_source,
//   changes.chat.newest_at und changes.color_area in update_source
// 24 seit P17 B1: Durchlauf des Reglers (settings und update_settings mit color_mode und
//   color_cycle_min; color_vote und «event: hue» mit mode, cycle_ms, anchor_hue, anchor_elapsed_ms,
//   clock_ms, color_vote dazu mit rewards_paused); Spur B setzt gleich 24 (Plan P17, 8.2)
// 25 seit P17b-1: Modus «Fest» des Reglers (color_mode und mode nehmen "fixed"; settings und
//   update_settings mit color_fixed_hue; color_vote und «event: hue» mit fixed_hue, fixed_from_hue,
//   fixed_elapsed_ms)
// 26 seit P17b-3: eine Farbwahl für alles; fixed_hue, fixed_from_hue und fixed_elapsed_ms in
//   color_vote und «event: hue» in jedem Modus (bei points ohne Stimme gilt der feste Farbton);
//   changes.background ohne hue_mode und hue
// (Begründung: docs/08-kern-schnittstelle.md, «Version»).
inline constexpr int kProtocolVersion = 26;
// Längste erlaubte Zeile (ohne Zeilenende). Längere Zeilen beenden die Verbindung.
inline constexpr qsizetype kMaxMessageBytes = 16 * 1024 * 1024;

// Werte des Feldes «type»
namespace msg {
inline constexpr char kHello[] = "hello";
inline constexpr char kGetOverlayList[] = "get_overlay_list";
inline constexpr char kGetOverlay[] = "get_overlay";
inline constexpr char kQuitRequest[] = "quit_request";
inline constexpr char kOverlayList[] = "overlay_list";
inline constexpr char kOverlay[] = "overlay";
inline constexpr char kOverlayChanged[] = "overlay_changed";
inline constexpr char kOverlayRemoved[] = "overlay_removed";
inline constexpr char kStats[] = "stats";
inline constexpr char kConnections[] = "connections";
inline constexpr char kQuitReply[] = "quit_reply";
inline constexpr char kError[] = "error";
// P08: Schriften und Änderungen
inline constexpr char kGetFonts[] = "get_fonts";
inline constexpr char kFontList[] = "font_list";
inline constexpr char kChangeResult[] = "change_result";
inline constexpr char kCreateOverlay[] = "create_overlay";
inline constexpr char kRenameOverlay[] = "rename_overlay";
inline constexpr char kCopyOverlay[] = "copy_overlay";
inline constexpr char kRemoveOverlay[] = "remove_overlay";
inline constexpr char kMoveOverlay[] = "move_overlay";
inline constexpr char kCreateFolder[] = "create_folder";
inline constexpr char kRenameFolder[] = "rename_folder";
inline constexpr char kRemoveFolder[] = "remove_folder";
inline constexpr char kMoveFolder[] = "move_folder";
inline constexpr char kSetFolderExpanded[] = "set_folder_expanded";
inline constexpr char kAddImageSource[] = "add_image_source";
inline constexpr char kAddVideoSource[] = "add_video_source";
inline constexpr char kAddTextSource[] = "add_text_source";
inline constexpr char kAddChatSource[] = "add_chat_source";             // P16 G2
inline constexpr char kAddBackgroundSource[] = "add_background_source"; // P16 G2
inline constexpr char kAddColorAreaSource[] = "add_color_area_source";  // P17 G2
inline constexpr char kRemoveSource[] = "remove_source";
inline constexpr char kMoveSource[] = "move_source";
inline constexpr char kUpdateSource[] = "update_source";
inline constexpr char kSetTextFont[] = "set_text_font";
inline constexpr char kReplaceImageFile[] = "replace_image_file";
// P09: Auflösung eines Overlays (Entscheid 5)
inline constexpr char kSetOverlaySize[] = "set_overlay_size";
// P10-vor: Einstellungen des Kerns (kern.ini)
inline constexpr char kGetSettings[] = "get_settings";
inline constexpr char kSettings[] = "settings";
inline constexpr char kUpdateSettings[] = "update_settings";
inline constexpr char kResetSettings[] = "reset_settings"; // P10, Punkt 77
// P10: Ausgabe ein/aus (E-24)
inline constexpr char kSetOverlayOutput[] = "set_overlay_output";
// P10: Neuer Token und Adresse der Browserquelle (E-12)
inline constexpr char kNewToken[] = "new_token";
inline constexpr char kGetBrowserSource[] = "get_browser_source";
inline constexpr char kBrowserSource[] = "browser_source";
inline constexpr char kServerStatus[] = "server_status";
// P10b: Dock «Medien» (E-28)
inline constexpr char kGetMediaList[] = "get_media_list";
inline constexpr char kMediaList[] = "media_list";
inline constexpr char kImportProgress[] = "import_progress";
inline constexpr char kAddMedia[] = "add_media";
inline constexpr char kRenameMedia[] = "rename_media";
inline constexpr char kMoveMedia[] = "move_media";
inline constexpr char kRemoveMedia[] = "remove_media";
inline constexpr char kCreateMediaFolder[] = "create_media_folder";
inline constexpr char kRenameMediaFolder[] = "rename_media_folder";
inline constexpr char kRemoveMediaFolder[] = "remove_media_folder";
inline constexpr char kMoveMediaFolder[] = "move_media_folder";
inline constexpr char kSetMediaFolderExpanded[] = "set_media_folder_expanded";
inline constexpr char kCancelImport[] = "cancel_import";
// P10c: Verbindung zu OBS
inline constexpr char kObsStatus[] = "obs_status";
inline constexpr char kObsSources[] = "obs_sources";
inline constexpr char kObsCreateSource[] = "obs_create_source";
inline constexpr char kObsAddToScene[] = "obs_add_to_scene";
// P12b b3: Ausgänge für den Ton und ihr Zustand
inline constexpr char kAudioOutputs[] = "audio_outputs";
// P13: Ereignisfluss, nur auf Bestellung
inline constexpr char kSubscribeEvents[] = "subscribe_events";
inline constexpr char kEventHistory[] = "event_history";
inline constexpr char kEvent[] = "event";
inline constexpr char kEventsDropped[] = "events_dropped";
// P13: Anbindung an Twitch
inline constexpr char kTwitchStatus[] = "twitch_status";
inline constexpr char kTwitchLoginStart[] = "twitch_login_start";
inline constexpr char kTwitchLoginCancel[] = "twitch_login_cancel";
inline constexpr char kTwitchLogout[] = "twitch_logout";
// P16 A12: Anbindung an YouTube
inline constexpr char kYouTubeStatus[] = "youtube_status";
inline constexpr char kYouTubeLoginStart[] = "youtube_login_start";
inline constexpr char kYouTubeLoginCancel[] = "youtube_login_cancel";
inline constexpr char kYouTubeLogout[] = "youtube_logout";
} // namespace msg

// Alle Typen von Änderungen (Fenster → Kern), in der Reihenfolge von docs/08.
QStringList changeTypes();
bool isChangeType(const QString &type);

// Fehlercodes in der Nachricht «error»
namespace err {
inline constexpr char kInvalidJson[] = "invalid_json";
inline constexpr char kInvalidMessage[] = "invalid_message";
inline constexpr char kUnknownType[] = "unknown_type";
inline constexpr char kHelloMissing[] = "hello_missing";
inline constexpr char kProtocolVersion[] = "protocol_version";
inline constexpr char kUnknownOverlay[] = "unknown_overlay";
inline constexpr char kMessageTooLong[] = "message_too_long";
// P08: Antworten auf Änderungen (change_result)
inline constexpr char kUnknownSource[] = "unknown_source";
inline constexpr char kUnknownFolder[] = "unknown_folder";
inline constexpr char kRejected[] = "rejected";       // Modell oder Datei lehnt ab
inline constexpr char kSaveFailed[] = "save_failed";  // verzögertes Speichern gescheitert (error)
inline constexpr char kCanceled[] = "canceled";       // P10b: Übernehmen abgebrochen
inline constexpr char kInUse[] = "in_use";            // P10b: Datei wird von Quellen verwendet
// P10c: Quellen in OBS
inline constexpr char kObsNotConnected[] = "obs_not_connected"; // auch: Verbindung während der Anfrage verloren
inline constexpr char kObsNameTaken[] = "obs_name_taken";
inline constexpr char kObsSourceMissing[] = "obs_source_missing";
inline constexpr char kObsTimeout[] = "obs_timeout";
} // namespace err

// Eine Zeile: kompaktes JSON (enthält nie ein Zeilenende) und «\n».
QByteArray encodeMessage(const QJsonObject &message);
// Liest eine Zeile (ohne «\n»): muss ein JSON-Objekt mit Text im Feld «type» sein.
bool decodeMessage(const QByteArray &line, QJsonObject *message, QString *error);
QString messageType(const QJsonObject &message);

// Zerlegt den Datenstrom einer Verbindung in Zeilen.
class LineSplitter
{
public:
    enum class Result { None, Line, TooLong };

    void append(const QByteArray &data) { m_buffer.append(data); }
    // Line: *line enthält die nächste Zeile ohne «\n». TooLong: eine Zeile ist länger als
    // kMaxMessageBytes; die Verbindung ist dann zu beenden.
    Result next(QByteArray *line);

private:
    QByteArray m_buffer;
};

// Begrüssung, in beide Richtungen gleich aufgebaut.
struct Hello
{
    QString program;        // «dss-core», «dss-app», …
    QString version;        // Version des Programms
    int protocolVersion = 0;
    // Nur vom Kern (P09): Datenordner als absoluter Pfad. Das Fenster liest Bilder, Videos und
    // Schriften für den Zeichner von dort (K-03). Leer = nicht angegeben.
    QString dataDir = {};

    bool operator==(const Hello &) const = default;
};
QJsonObject helloMessage(const Hello &hello);
bool parseHello(const QJsonObject &message, Hello *hello, QString *error);

// Eintrag der Overlay-Liste.
struct OverlaySummary
{
    QUuid id;
    QString name;
    QString address;
    int width = 0;
    int height = 0;
    int sourceCount = 0;
    bool output = true; // P10 (E-24): Ausgabe ein/aus

    bool operator==(const OverlaySummary &) const = default;
};
OverlaySummary summarizeOverlay(const Overlay &overlay);

// overlay_list (seit Version 2): Einträge in der Reihenfolge der Liste mit Ordnern (liste.json).
struct OverlayListData
{
    OverlayLayout layout;             // nur Kennungen, wie liste.json
    QList<OverlaySummary> overlays;   // in der Reihenfolge der Liste
    QString listError;                // leer, wenn liste.json gültig ist

    const OverlaySummary *summary(const QUuid &id) const;
    bool operator==(const OverlayListData &) const = default;
};
// Einträge zu Kennungen ohne Zusammenfassung werden übergangen.
QJsonObject overlayListMessage(const OverlayLayout &layout, const QList<OverlaySummary> &summaries,
                               const QString &listError = QString());
bool parseOverlayList(const QJsonObject &message, OverlayListData *data, QString *error);

// type: msg::kOverlay (Antwort auf get_overlay) oder msg::kOverlayChanged. Das Overlay steht im
// Feld «overlay» im Format der Overlay-Datei (docs/06-overlay-format.md), ohne Token.
// Seit Version 4 (P09b) steht im Feld «media_sizes» die Originalgrösse der Bild- und
// Videodateien des Overlays: {"media/…": {"width": …, "height": …}}; Pflicht, darf leer sein.
QJsonObject overlayMessage(const char *type, const Overlay &overlay, const MediaSizes &sizes);
bool parseOverlayMessage(const QJsonObject &message, Overlay *overlay, MediaSizes *sizes,
                         QString *error);

// overlay_removed und get_overlay: nur die Kennung im Feld «id».
QJsonObject overlayIdMessage(const char *type, const QUuid &id);
bool parseOverlayId(const QJsonObject &message, QUuid *id, QString *error);

QJsonObject statsMessage(const SystemStats &stats);
bool parseStats(const QJsonObject &message, SystemStats *stats, QString *error);

using ConnectionStates = QHash<Connection, ConnectionState>;
QJsonObject connectionsMessage(const ConnectionStates &states);
bool parseConnections(const QJsonObject &message, ConnectionStates *states, QString *error);

struct QuitReply
{
    bool accepted = false;
    int otherWindows = 0;

    bool operator==(const QuitReply &) const = default;
};
QJsonObject quitReplyMessage(const QuitReply &reply);
bool parseQuitReply(const QJsonObject &message, QuitReply *reply, QString *error);

struct ErrorInfo
{
    QString code;
    QString message;
    QString request; // Typ der Anfrage, auf die sich der Fehler bezieht; leer, wenn keine

    bool operator==(const ErrorInfo &) const = default;
};
QJsonObject errorMessage(const ErrorInfo &error);
bool parseError(const QJsonObject &message, ErrorInfo *error, QString *parseErrorText);

// Nachricht ohne weitere Felder (get_overlay_list, quit_request, get_fonts).
QJsonObject simpleMessage(const char *type);

// font_list: alle Schnitte zur Auswahl (Teil F) und eine Meldung, wenn ein Teil fehlt.
QJsonObject fontListMessage(const QList<FontFace> &faces, const QString &fontError);
bool parseFontList(const QJsonObject &message, QList<FontFace> *faces, QString *fontError,
                   QString *error);

// Änderung einzelner Eigenschaften einer Quelle im Feld «changes» von update_source.
QJsonObject sourceChangesToJson(const SourceChanges &changes);
bool sourceChangesFromJson(const QJsonObject &object, SourceChanges *changes, QString *error);

// Änderung vom Fenster an den Kern (P08). Welche Felder zu welchem Typ gehören, steht in
// docs/08-kern-schnittstelle.md; die übrigen bleiben leer.
struct ChangeRequest
{
    QString type;                 // einer aus changeTypes()
    qint64 requestId = 0;         // vom Fenster gewählt, kommt in change_result zurück
    QUuid overlayId;
    QUuid sourceId;
    QUuid folderId;               // bei move_overlay das Ziel, null = oberste Ebene
    QUuid parentId;               // P10b: create_media_folder, move_media_folder; null = oberste Ebene
    QString name;
    // Pfad der Datei des Nutzers oder Verweis "media/…" (Schrift; seit P10b auch Bild und Video
    // aus der Medienliste und die Änderungen der Medien)
    QString file;
    int width = 0;
    int height = 0;
    int index = 0;
    bool changeAddress = false;   // rename_overlay
    bool expanded = false;        // set_folder_expanded
    bool output = true;           // set_overlay_output (P10, E-24)
    std::optional<int> weight;    // set_text_font; leer = aus der Datei
    std::optional<bool> italic;   // set_text_font; leer = aus der Datei
    SourceChanges changes;        // update_source
    qint64 importId = 0;          // P10b: cancel_import
    // P10b: add_image_source, add_video_source. Mitte der neuen Quelle in Pixeln des Overlays
    // (beide oder keiner; leer = Lage 0/0 wie bisher) und Stelle in der Zeichenreihenfolge wie
    // bei move_source (leer = zuoberst).
    std::optional<int> centerX;
    std::optional<int> centerY;
    std::optional<int> insertIndex;

    bool operator==(const ChangeRequest &) const = default;
};
QJsonObject changeRequestMessage(const ChangeRequest &request);
bool parseChangeRequest(const QJsonObject &message, ChangeRequest *request, QString *error);
// request_id einer Nachricht, -1 wenn keine gültige da ist (für die Antwort auf eine sonst
// ungültige Änderung).
qint64 messageRequestId(const QJsonObject &message);

// Antwort des Kerns auf eine Änderung, nur an das Fenster, das sie geschickt hat.
struct ChangeResult
{
    qint64 requestId = 0;
    bool ok = false;
    QUuid id;         // neu angelegtes Overlay, Ordner oder Quelle (sonst null)
    QString code;     // bei !ok, siehe err
    QString message;  // bei !ok, auf Deutsch
    QString warning = {}; // P09: bei ok ein Hinweis (zum Beispiel Grösse der Datei nicht lesbar)

    bool operator==(const ChangeResult &) const = default;
};
QJsonObject changeResultMessage(const ChangeResult &result);
bool parseChangeResult(const QJsonObject &message, ChangeResult *result, QString *error);

// settings (P10-vor): Einstellungen des Kerns, Antwort auf get_settings und nach jeder Änderung an
// alle. portMin/portMax: gültiger Bereich (das Fenster stellt sein Zahlenfeld danach ein).
struct SettingsInfo
{
    CoreSettings settings;
    int portMin = kPortMin;
    int portMax = kPortMax;
    QString file;  // Pfad von kern.ini
    QString error; // Datei ungültig (Änderungen werden abgewiesen); leer, wenn gültig
    // P10c: Das Fenster erfährt nur, ob ein Passwort gespeichert ist, nie das Passwort (Regel 12).
    bool obsPasswordSet = false;
    // P12b b3: gültiger Bereich des Versatzes (settings.audioRoutes)
    int audioOffsetMinMs = kAudioOffsetMinMs;
    int audioOffsetMaxMs = kAudioOffsetMaxMs;
    // P13: nur, ob ein Client Secret von Twitch gespeichert ist, nie das Secret (Regel 12).
    bool twitchClientSecretSet = false;
    // P16 A: nur, ob ein Client Secret von Google gespeichert ist (Regel 12); Bereich des Kontingents.
    bool youtubeClientSecretSet = false;
    int youtubeQuotaMin = kYouTubeQuotaMin;
    int youtubeQuotaMax = kYouTubeQuotaMax;

    bool operator==(const SettingsInfo &) const = default;
};
QJsonObject settingsMessage(const SettingsInfo &info);
bool parseSettings(const QJsonObject &message, SettingsInfo *info, QString *error);

// update_settings (P10-vor): nur angegebene Werte ändern sich, mindestens einer. Antwort wie bei
// Änderungen: change_result (ungültiger Wert: ok false, code rejected, Meldung des Kerns).
struct SettingsUpdate
{
    qint64 requestId = 0;
    std::optional<int> port;
    std::optional<QString> homeAddress;
    // P10c: Verbindung zu OBS. obsPassword: fehlt = behalten, leer = löschen, sonst neu. Der Kern
    // schickt es nie zurück und schreibt es nie ins Protokoll (Regel 12).
    std::optional<bool> obsEnabled;
    std::optional<QString> obsHost;
    std::optional<int> obsPort;
    std::optional<QString> obsPassword;
    // P12b b3: je Zweck (audioPurposeIds) Ausgang und/oder Versatz; Zweck und Bereich prüft der Kern.
    QMap<QString, AudioRouteChange> audioRoutes = {};
    // P13: Anbindung an Twitch. twitchClientSecret wie obsPassword: fehlt = behalten, leer =
    // löschen, sonst neu; nie zurück, nie ins Protokoll.
    std::optional<bool> twitchEnabled = {};
    std::optional<QString> twitchClientId = {};
    std::optional<QString> twitchClientSecret = {};
    // P15 d2: Kamera-Dienst (Abschnitt [kamera-dienst]). Ein neuer Versuch kommt ohnehin alle 2 s;
    // gleiche Werte lassen die Verbindung darum unberührt (anders als obs_enabled).
    std::optional<bool> cameraEnabled = {};
    std::optional<QString> cameraHost = {};
    std::optional<int> cameraPort = {};
    // P16 A: Anbindung an YouTube (Abschnitt [youtube]); youtubeClientSecret wie twitchClientSecret.
    std::optional<bool> youtubeEnabled = {};
    std::optional<QString> youtubeClientId = {};
    std::optional<QString> youtubeClientSecret = {};
    std::optional<int> youtubeQuota = {};
    // P16 B6: Farbwahl ([farbwahl] kosten, halbwertszeit_min). Neue Kosten gehen auch an die
    // Belohnungen auf Twitch, die das Studio angelegt hat.
    std::optional<int> colorVoteCost = {};
    std::optional<int> colorVoteHalfLifeMinutes = {};
    // P17 B1: Durchlauf ([farbwahl] modus, runde_min); Bereich der Runde prüft der Kern
    std::optional<ReglerMode> colorMode = {};
    std::optional<int> colorCycleMinutes = {};
    // P17b-1: fester Farbton ([farbwahl] farbton); Bereich prüft der Kern (validateReglerFixedHue)
    std::optional<double> colorFixedHue = {};

    bool operator==(const SettingsUpdate &) const = default;
};
QJsonObject settingsUpdateMessage(const SettingsUpdate &update);
bool parseSettingsUpdate(const QJsonObject &message, SettingsUpdate *update, QString *error);
// reset_settings (P10, Punkt 77): nur request_id. Antwort settings an alle, dann change_result
// (bei ok mit warning = Hinweis auf die umbenannte alte Datei).
QJsonObject resetSettingsMessage(qint64 requestId);
bool parseResetSettings(const QJsonObject &message, qint64 *requestId, QString *error);

// browser_source (P10): Adresse der Browserquelle eines Overlays mit Token, nur an die Verbindung,
// die mit get_browser_source danach gefragt hat; danach nach jeder Änderung der Adresse (neuer
// Token, neue lesbare Adresse, Port, Adresse im Heimnetz) von selbst. url leer: keine Adresse
// möglich, Grund in problem.
struct BrowserSourceInfo
{
    QUuid overlayId;
    QString url;
    QString problem;

    bool operator==(const BrowserSourceInfo &) const = default;
};
QJsonObject browserSourceMessage(const BrowserSourceInfo &info);
bool parseBrowserSource(const QJsonObject &message, BrowserSourceInfo *info, QString *error);
// server_status (P10): Zustand des Overlay-Servers, nach hello und nach jeder Änderung an alle.
// Ohne Token. enabled false: Kern ohne Overlay-Server gebaut (Schalter DSS_CORE_OVERLAY_SERVER).
struct ServerStatusInfo
{
    bool enabled = false;
    QStringList listening;     // «127.0.0.1:8081», …
    QStringList problems;      // Port belegt, Adresse fehlt, … (auf Deutsch)
    QString invalidUse;        // Hinweis: eine Browserquelle benutzt eine ungültige Adresse; leer = keiner
    QHash<QUuid, int> pages;   // verbundene Seiten je Overlay

    bool operator==(const ServerStatusInfo &) const = default;
};
QJsonObject serverStatusMessage(const ServerStatusInfo &info);
bool parseServerStatus(const QJsonObject &message, ServerStatusInfo *info, QString *error);

// audio_outputs (P12b b3): Ausgänge für den Ton (media.class «Audio/Sink» in PipeWire) und Zustand
// des Ausgangs je Zweck, nach hello und nach jeder Änderung an alle. enabled false: Kern ohne Ton
// gebaut (Schalter DSS_CORE_AUDIO), dann ohne Geräte und Zwecke.
struct AudioDeviceInfo
{
    QString name;        // node.name, Wert für audio_routes.output
    QString description; // Anzeige
    bool isDefault = false; // Standardausgang des Systems (nur Anzeige, nie vorgewählt)

    bool operator==(const AudioDeviceInfo &) const = default;
};
// Zustand des Ausgangs eines Zwecks
QStringList audioRouteStates(); // no_pipewire, no_target, missing, connecting, playing, error
struct AudioRouteStatus
{
    QString state;  // aus audioRouteStates()
    QString detail; // Grund (Fehlertext, fremder Knoten); leer = keiner

    bool operator==(const AudioRouteStatus &) const = default;
};
struct AudioOutputsInfo
{
    bool enabled = false;
    QList<AudioDeviceInfo> devices;
    QMap<QString, AudioRouteStatus> routes; // je Zweck

    bool operator==(const AudioOutputsInfo &) const = default;
};
QJsonObject audioOutputsMessage(const AudioOutputsInfo &info);
bool parseAudioOutputs(const QJsonObject &message, AudioOutputsInfo *info, QString *error);

// obs_status (P10c, T-05): Einzelheiten der Verbindung zu OBS, nach hello und nach jeder Änderung an
// alle. Der Zustand selbst (Farbe des Knopfes) steht in connections. Ohne Adresse und ohne Passwort.
struct ObsSceneInfo
{
    QString uuid;
    QString name;

    bool operator==(const ObsSceneInfo &) const = default;
};
struct ObsStatusInfo
{
    QString message;            // Beschreibung des Zustands auf Deutsch; leer, wenn verbunden
    QString obsVersion;         // leer, solange unbekannt
    QString websocketVersion;
    ObsSceneInfo currentScene;  // leer, solange nicht verbunden
    QList<ObsSceneInfo> scenes; // Reihenfolge wie in OBS

    bool operator==(const ObsStatusInfo &) const = default;
};
QJsonObject obsStatusMessage(const ObsStatusInfo &info);
bool parseObsStatus(const QJsonObject &message, ObsStatusInfo *info, QString *error);

// twitch_status (P13, Plan 2.7): Einzelheiten der Anbindung an Twitch, nach hello und nach jeder
// Änderung an alle. Der Zustand des Kanals (Farbe des Knopfes) steht in connections. Ohne Token und
// ohne device_code; user_code nur während einer Anmeldung (das Fenster zeigt ihn an).
struct TwitchLoginPending
{
    QString userCode;
    QString verificationUri;
    QDateTime expiresAt; // UTC

    bool operator==(const TwitchLoginPending &) const = default;
};
// Zustand eines Kontos
QStringList twitchAccountStates(); // off, checking, ok, expired, error
struct TwitchAccountInfo
{
    QString state = QStringLiteral("off");
    QString message; // auf Deutsch; leer, wenn alles gut
    QString login;
    QString userId;
    QStringList missingScopes;
    std::optional<TwitchLoginPending> loginPending;

    bool operator==(const TwitchAccountInfo &) const = default;
};
struct TwitchSubscriptionInfo
{
    QString type;
    bool ok = false;
    QString problem; // leer, wenn aktiv

    bool operator==(const TwitchSubscriptionInfo &) const = default;
};
struct TwitchStatusInfo
{
    bool enabled = false;  // false: Kern ohne Twitch gebaut (Schalter DSS_CORE_TWITCH)
    QString message;       // Zustand des Kanals und von EventSub auf Deutsch; leer, wenn verbunden
    bool live = false;
    QList<TwitchSubscriptionInfo> subscriptions;
    TwitchAccountInfo channel;
    TwitchAccountInfo bot;
    QString badgeProblem;  // «Abzeichen nicht aktiv: …»; leer, wenn der Bot mit Abzeichen sendet

    bool operator==(const TwitchStatusInfo &) const = default;
};
QJsonObject twitchStatusMessage(const TwitchStatusInfo &info);
bool parseTwitchStatus(const QJsonObject &message, TwitchStatusInfo *info, QString *error);

// twitch_login_start, twitch_login_cancel, twitch_logout (P13): Konto «channel» oder «bot». Antwort
// change_result (ok false, code rejected: Twitch aus oder nicht gebaut).
struct TwitchAccountRequest
{
    qint64 requestId = 0;
    QString account; // channel, bot

    bool operator==(const TwitchAccountRequest &) const = default;
};
QJsonObject twitchAccountRequestMessage(const char *type, const TwitchAccountRequest &request);
bool parseTwitchAccountRequest(const QJsonObject &message, TwitchAccountRequest *request, QString *error);

// obs_sources (P10c, E-29): Quelle in OBS je Overlay, nach hello und nach jeder Änderung an alle.
// Ohne URL und ohne Token. none: keine Zuordnung, present: Quelle da, missing: Zuordnung da, Quelle
// in OBS nicht (F7).
enum class ObsSourceState { None, Present, Missing };
struct ObsSourceInfo
{
    QUuid overlayId;
    ObsSourceState state = ObsSourceState::None;
    QString inputName;

    bool operator==(const ObsSourceInfo &) const = default;
};
QJsonObject obsSourcesMessage(const QList<ObsSourceInfo> &sources);
bool parseObsSources(const QJsonObject &message, QList<ObsSourceInfo> *sources, QString *error);

// obs_create_source (mit name), obs_add_to_scene (ohne name). Antwort: change_result; die Antwort
// kommt später, OBS antwortet über das Netz.
struct ObsSourceRequest
{
    qint64 requestId = 0;
    QUuid overlayId;
    QString sceneUuid;
    QString name;

    bool operator==(const ObsSourceRequest &) const = default;
};
QJsonObject obsCreateSourceMessage(const ObsSourceRequest &request);
bool parseObsCreateSource(const QJsonObject &message, ObsSourceRequest *request, QString *error);
QJsonObject obsAddToSceneMessage(const ObsSourceRequest &request);
bool parseObsAddToScene(const QJsonObject &message, ObsSourceRequest *request, QString *error);

// media_list (P10b, E-28): Namen und Ordner aller Mediendateien, nach hello, auf get_media_list
// und nach jeder Änderung an alle.
struct MediaFileData
{
    MediaEntry entry;
    MediaKind kind = MediaKind::Image;
    qint64 bytes = 0;
    QString codec;              // Video: Name in FFmpeg ("vp9", "hevc", …); leer = unbekannt
    qint64 durationMs = 0;      // P14 t: Länge eines Tons in ms; 0 = unbekannt oder kein Ton
    QString browserProblem;     // Hinweis, wenn die Browserquelle die Datei nicht abspielt
    QList<MediaUsage> usedIn;   // leer = ungenutzt, darf gelöscht werden

    bool operator==(const MediaFileData &) const = default;
};
struct MediaListData
{
    QList<MediaFolder> folders;
    QList<MediaFileData> files;
    QString error;  // medien.json ungültig (Umbenennen und Ordner abgewiesen); leer = gültig

    const MediaFileData *file(const QString &reference) const;
    bool operator==(const MediaListData &) const = default;
};
QJsonObject mediaListMessage(const MediaListData &data);
bool parseMediaList(const QJsonObject &message, MediaListData *data, QString *error);

// import_progress (P10b, Punkt 73): alle laufenden Übernahmen, an alle, höchstens alle 200 ms,
// solange sich etwas ändert, und einmal leer, wenn die letzte fertig ist.
struct ImportProgressData
{
    qint64 importId = 0;  // für cancel_import
    QString name;         // ursprünglicher Dateiname
    QUuid folder;         // Ordner der Medienliste (add_media), null = oberste Ebene
    int percent = 0;      // 0 bis 100

    bool operator==(const ImportProgressData &) const = default;
};
QJsonObject importProgressMessage(const QList<ImportProgressData> &imports);
bool parseImportProgress(const QJsonObject &message, QList<ImportProgressData> *imports,
                         QString *error);

// get_browser_source: Kennung des Overlays; null = keine Adresse mehr schicken.
QJsonObject getBrowserSourceMessage(const QUuid &overlayId);
bool parseGetBrowserSource(const QJsonObject &message, QUuid *overlayId, QString *error);

// subscribe_events (P13, Plan 1.5): Ereignisse für diese Verbindung bestellen. types: Filter
// (genaue Typen oder Vorsilben mit Punkt, src/events/eventtypes.h); leer = abbestellen. history:
// zuerst event_history mit dem Verlauf zu diesen Filtern. Ohne Bestellung kommt nichts.
struct SubscribeEvents
{
    QStringList types;
    bool history = false;

    bool operator==(const SubscribeEvents &) const = default;
};
QJsonObject subscribeEventsMessage(const SubscribeEvents &request);
// Prüft auch die Filter gegen die Typenliste.
bool parseSubscribeEvents(const QJsonObject &message, SubscribeEvents *request, QString *error);
// event_history: Verlauf (höchstens 200, älteste zuerst), nur an die bestellende Verbindung.
QJsonObject eventHistoryMessage(const QList<events::Event> &events);
bool parseEventHistory(const QJsonObject &message, QList<events::Event> *events, QString *error);
// event: ein neues Ereignis, nur an Verbindungen, deren Bestellung passt.
QJsonObject eventMessage(const events::Event &event);
bool parseEventMessage(const QJsonObject &message, events::Event *event, QString *error);
// events_dropped (Gegendruck): count Ereignisse für diese Verbindung verworfen, weil mehr als
// kEventBacklogBytes ungesendet lagen.
inline constexpr qint64 kEventBacklogBytes = 1024 * 1024;
QJsonObject eventsDroppedMessage(qint64 count);
bool parseEventsDropped(const QJsonObject &message, qint64 *count, QString *error);

// --- P16 A5: Chat-Quelle (Version 21), docs/08-kern-schnittstelle.md, «Chat-Quelle» ---

namespace msg {
inline constexpr char kOverlayChat[] = "overlay_chat"; // Kern → Fenster, an alle
} // namespace msg

// Fertiger Stand einer Chat-Quelle (K-04: der Kern bricht um, die Zeichner nie). Alle Lagen in
// Pixeln des Overlays relativ zur Ecke links oben der Nachricht, x ab dem linken Rand des Kastens
// (chatlayout.h). Bilder als Schlüssel (SHA-256 der echten Adresse, hex): die Seite lädt
// …/chat-bild/<key>, das Fenster die Adresse aus ChatSourceInfo::images.
struct ChatRunInfo
{
    QString text;            // Text; beim Emote sein Name (Ersatz, solange das Bild fehlt)
    QString emote;           // Schlüssel des Bildes; leer = Text
    double x = 0;
    double width = 0;
    double height = 0;       // nur Emote: Bildhöhe, senkrecht mittig in der Zeile
    bool animated = false;   // nur Emote
    bool overlay = false;    // nur Emote: Zero-Width, über dem vorigen Emote

    bool operator==(const ChatRunInfo &) const = default;
};
struct ChatLineInfo
{
    double y = 0;            // Oberkante der Zeile
    QList<ChatRunInfo> runs;

    bool operator==(const ChatLineInfo &) const = default;
};
struct ChatGifInfo
{
    QString gif;             // Schlüssel des Bildes
    double x = 0;
    double y = 0;            // Oberkante, oben bündig in der GIF-Zeile
    double width = 0;
    double height = 0;

    bool operator==(const ChatGifInfo &) const = default;
};
struct ChatMessageInfo
{
    QString id;              // "twitch:<message_id>" bzw. "youtube:<id>"
    QString platform;        // "twitch" oder "youtube"
    QString name;            // wenn nötig mit «…» gekürzt
    QString nameColor;       // #RRGGBB, schon aufgehellt
    bool icon = false;       // Symbol der Plattform zeigen
    double iconSize = 0;
    double nameX = 0;
    double lineHeight = 0;
    double nameBaseline = 0; // ab Oberkante der Zeile
    double textBaseline = 0;
    QList<ChatLineInfo> lines; // Textzeilen unter der Kopfzeile
    QList<ChatGifInfo> gifs;
    double height = 0;       // ganze Nachricht
    double top = 0;          // Oberkante im Kasten, ohne Nachrücken
    qint64 ageMs = 0;        // Alter beim Senden
    std::optional<qint64> fadeAtMs; // Alter, ab dem ausgeblendet wird; leer = nie

    bool operator==(const ChatMessageInfo &) const = default;
};
struct ChatSourceInfo
{
    QUuid overlayId;
    QUuid source;
    QList<ChatMessageInfo> messages; // nur was in den Kasten passt, älteste zuerst
    QMap<QString, QString> images;   // Schlüssel → echte Adresse (nur im Fenster)

    bool operator==(const ChatSourceInfo &) const = default;
};
// Eine Quelle als JSON ohne overlay_id und source; withImages = false für die Seite (SSE chat).
QJsonObject chatSourceToJson(const ChatSourceInfo &info, bool withImages);
// overlay_chat: alle Chat-Quellen aller Overlays, nach hello und bei jeder Änderung an alle.
QJsonObject overlayChatMessage(const QList<ChatSourceInfo> &sources);
bool parseOverlayChat(const QJsonObject &message, QList<ChatSourceInfo> *sources, QString *error);

// --- P16 A12: YouTube (Version 21), docs/08-kern-schnittstelle.md, «YouTube» ---

// youtube_status: Einzelheiten der Anbindung an YouTube, nach hello und nach jeder Änderung an alle.
// Der Zustand für den Knopf steht in connections.youtube. Ohne Token; die Adresse der Zustimmung
// (mit state) nur während einer Anmeldung, das Fenster öffnet sie im Browser.
struct YouTubeLoginPending
{
    QString authorizationUrl;
    QDateTime expiresAt; // UTC

    bool operator==(const YouTubeLoginPending &) const = default;
};
QStringList youtubeAccountStates(); // off, checking, ok, expired, error (wie twitchAccountStates)
QStringList youtubeChatStates();    // off, no_login, searching, live, quota_stop, error
struct YouTubeStatusInfo
{
    bool enabled = false; // false: Kern ohne YouTube gebaut (Schalter DSS_CORE_YOUTUBE)
    // Konto
    QString accountState = QStringLiteral("off");
    QString accountMessage; // auf Deutsch; leer, wenn alles gut
    QString channelId;
    QString channelTitle;
    std::optional<YouTubeLoginPending> loginPending;
    // Live-Chat
    QString chatState = QStringLiteral("off");
    QString chatMessage;
    QString broadcastTitle; // leer ohne aktiven Stream
    // Kontingent des Tages von Google (Pazifikzeit)
    int quotaUsed = 0;
    int quotaLimit = kYouTubeQuotaDefault;
    int quotaStopAt = 0;      // ab hier hält der Kern an (95 %)
    bool quotaStopped = false;
    QDateTime quotaResetAt;   // nächster Tageswechsel, UTC; ungültig ohne YouTube

    bool operator==(const YouTubeStatusInfo &) const = default;
};
QJsonObject youtubeStatusMessage(const YouTubeStatusInfo &info);
bool parseYouTubeStatus(const QJsonObject &message, YouTubeStatusInfo *info, QString *error);

// youtube_login_start, youtube_login_cancel, youtube_logout: nur request_id (ein Konto). Antwort
// change_result (ok false, code rejected: YouTube aus oder nicht gebaut).
QJsonObject youtubeRequestMessage(const char *type, qint64 requestId);
bool parseYouTubeRequest(const QJsonObject &message, qint64 *requestId, QString *error);

// P16 B2: background_files (Kern → Fenster, Version 22), nach hello und bei jeder Änderung an alle:
// je Datei ("image", "waves", "glow") present, sha256, width, height, error (backgroundfiles.h).
namespace msg {
inline constexpr char kBackgroundFiles[] = "background_files";
}
QJsonObject backgroundFilesMessage(const BackgroundFilesInfo &info);
bool parseBackgroundFiles(const QJsonObject &message, BackgroundFilesInfo *info, QString *error);

// P16 B6: Farbwahl mit Kanalpunkten (Version 22, Plan P16 3.3). color_vote (Kern → Fenster) nach
// hello und bei jeder Änderung an alle. Fenster → Kern: color_vote_reset (Stand leeren; die Rückfrage
// stellt das Fenster) und color_rewards_create (Belohnungen auf Twitch anlegen, nur per Knopf des
// Nutzers), je mit request_id; Antwort change_result.
namespace msg {
inline constexpr char kColorVote[] = "color_vote";
inline constexpr char kColorVoteReset[] = "color_vote_reset";
inline constexpr char kColorRewardsCreate[] = "color_rewards_create";
}
// Zustand der Belohnung einer Farbe auf Twitch
inline constexpr char kRewardMissing[] = "missing"; // keine
inline constexpr char kRewardCreated[] = "created"; // vom Studio angelegt
inline constexpr char kRewardForeign[] = "foreign"; // gleicher Titel schon da: zählen, nicht erledigen
inline constexpr char kRewardError[] = "error";     // Anlegen gescheitert (message)
struct ColorRewardInfo
{
    QString state;   // kReward*
    QString message; // bei error die Meldung, sonst leer
    bool operator==(const ColorRewardInfo &) const = default;
};
struct ColorVoteInfo
{
    std::optional<double> hue; // Zielfarbton 0 bis unter 360; leer ohne Stimme
    double fromHue = 0;        // Farbton zu Beginn des Übergangs
    qint64 transitionMs = 0;   // Dauer des Übergangs
    qint64 elapsedMs = 0;      // seit Beginn des Übergangs, beim Senden
    QMap<QString, qint64> points;            // Schlüssel der Farbe (voteColorKey) → verblasste Summe
    QMap<QString, ColorRewardInfo> rewards;  // Schlüssel der Farbe → Belohnung
    int halfLifeMinutes = 0;
    int cost = 0;
    QString fileError; // farbwahl.json ungültig (nicht überschrieben); leer, wenn gültig
    // P17 B1 (Version 24, Plan P17 3.3): Modus des Reglers; bei Auto läuft der Durchlauf ab
    // anchorHue, der Anker ist beim Senden anchorElapsedMs alt (bei Points anchorHue leer und
    // anchorElapsedMs 0, in JSON null). cycleMs: eine Runde laut [farbwahl] runde_min. clockMs:
    // monotone Uhr des Kerns beim Senden (Lichtlauf). rewardsPaused: Belohnungen auf Twitch pausiert.
    ReglerMode mode = ReglerMode::Points;
    qint64 cycleMs = 0;
    std::optional<double> anchorHue;
    qint64 anchorElapsedMs = 0;
    qint64 clockMs = 0;
    bool rewardsPaused = false;
    // P17b-1 (Version 25), P17b-3 (Version 26, in jedem Modus): der feste Farbton ([farbwahl]
    // farbton) und der Übergang dorthin (von fixedFromHue, beim Senden fixedElapsedMs alt). Gilt bei
    // Fixed und bei Points ohne Stimme.
    double fixedHue = kColorAreaDefaultHue;
    double fixedFromHue = kColorAreaDefaultHue;
    qint64 fixedElapsedMs = 0;
    bool operator==(const ColorVoteInfo &) const = default;
};
QJsonObject colorVoteMessage(const ColorVoteInfo &info);
bool parseColorVoteMessage(const QJsonObject &message, ColorVoteInfo *info, QString *error);
// type: msg::kColorVoteReset oder msg::kColorRewardsCreate
QJsonObject colorVoteRequestMessage(const char *type, qint64 requestId);
bool parseColorVoteRequest(const QJsonObject &message, qint64 *requestId, QString *error);

} // namespace dss
