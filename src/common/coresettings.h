#pragma once

#include "colorvote.h"
#include "configpaths.h"
#include "reglerstate.h"

#include <QByteArray>
#include <QDateTime>
#include <QHostAddress>
#include <QList>
#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

// Einstellungen des Kerns (P10-vor, Teil A 3): Datei kern.ini im Ordner der Einstellungen der
// Version (~/.config/dons-streaming-studio/ im Einsatz, ~/.config/dons-streaming-studio-
// entwicklung/ in Arbeit). Nur der Kern schreibt sie, atomar (QSaveFile); das Fenster ändert sie
// über die Schnittstelle (docs/08-kern-schnittstelle.md, «Einstellungen»). Inhalt: Port des
// Overlay-Servers und Adresse im Heimnetz (nur IPv4). Beide wirken erst mit dem Server (P10).
// Nur Qt Core und Qt Network (QHostAddress, QNetworkInterface), kein Qt Gui (Regel 9).
//
// Aufbau der Datei (UTF-8, eine Angabe je Zeile, «#» beginnt einen Kommentar):
//
//   [overlay-server]
//   port=8081
//   adresse-im-heimnetz=192.0.2.9
//   [obs]
//   aktiv=nein
//   adresse=192.0.2.116
//   port=4455
//   [ton-video]
//   ausgang=alsa_output.usb-…
//   versatz_ms=0
//   [ton-aktionen]
//   ausgang=
//   versatz_ms=0
//   [twitch]
//   aktiv=nein
//   client-id=…
//   [kamera-dienst]
//   aktiv=nein
//   adresse=192.0.2.30
//   port=8093
//   [youtube]
//   aktiv=nein
//   client-id=…
//   kontingent=10000
//   [farbwahl]
//   kosten=250
//   halbwertszeit_min=30
//
// Das Passwort von OBS steht nie hier, sondern verschlüsselt in obs-passwort.cred (P10c, Regel 12).
// P13: Token und Client Secret von Twitch ebenso nie (twitch-token.cred, twitch-bot-token.cred,
// twitch-client-secret.cred). P16 A12: von YouTube ebenso (youtube-token.cred,
// youtube-client-secret.cred).
// P12b b3: Ausgang je Zweck, ein Abschnitt je Zweck (kAudioPurposes); zuerst [ton-video] für den Ton
// der Videos. ausgang: node.name des Ausgangs in PipeWire, leer = kein Ausgang (kein Ton);
// versatz_ms: Weg des Tons hinter dem Ausgang (Mischpult, OBS), der Kern spielt so viel früher.
//
// Quellen:
//   QSaveFile: https://doc.qt.io/qt-6.8/qsavefile.html
//   QNetworkInterface: https://doc.qt.io/qt-6.8/qnetworkinterface.html (interfaceFromName,
//     addressEntries), QHostAddress: https://doc.qt.io/qt-6.8/qhostaddress.html
//   /proc/net/route: https://man7.org/linux/man-pages/man5/proc_pid_net.5.html (Standardroute
//     wie die LAN-Anzeige, defaultRouteInterface in systemstats.h)
//   Portgrenzen: ip(7), https://man7.org/linux/man-pages/man7/ip.7.html
//     (ip_local_port_range, ip_unprivileged_port_start), Werte auf dem Studio-PC gemessen

namespace dss {

// Gültige Ports (Begründung in docs/08-kern-schnittstelle.md, «Einstellungen»): ab 1024, weil
// tiefere Ports unter Linux besondere Rechte brauchen (ip_unprivileged_port_start = 1024), bis
// 32767, weil Linux die Ports ab 32768 (ip_local_port_range 32768 bis 60999) als Absender
// ausgehender Verbindungen vergibt; ein Port dort kann beim Start des Servers zufällig belegt sein.
inline constexpr int kPortMin = 1024;
inline constexpr int kPortMax = 32767;
// P10c: Port von obs-websocket auf dem Streaming-PC; dort gelten die Grenzen dieses PCs nicht.
inline constexpr int kObsPortMin = 1;
inline constexpr int kObsPortMax = 65535;
inline constexpr int kObsDefaultPort = 4455;
// P15 d2: Port des Kamera-Dienstes auf dem Streaming-PC (Plan P15, 4.); Grenzen wie bei OBS.
inline constexpr int kCameraServiceDefaultPort = 8093;
// P16 A12: Tagesgrenze des Kontingents der YouTube Data API in Einheiten. Standard 10 000 laut
// https://developers.google.com/youtube/v3/determine_quota_cost; ein Projekt kann bei Google mehr
// beantragen, darum bis 1 000 000. Unter 100 reicht es nicht einmal für eine Viertelstunde Chat.
inline constexpr int kYouTubeQuotaDefault = 10000;
inline constexpr int kYouTubeQuotaMin = 100;
inline constexpr int kYouTubeQuotaMax = 1000000;

// P12b b3: Zwecke der Tonausgänge: Kennung in der Schnittstelle und Abschnitt in kern.ini. Weitere
// Zwecke (Chat-Bot) kommen hier dazu, ohne Umbau (Antwort 2 des Nutzers, 2026-11-09).
// P14 t: «aktionen» für die Töne des Chat-Bots (Zeile «Ton Chat-Bot», Plan P14 Abschnitt 4.3);
// versatz_ms steht auch dort, wirkt aber nicht (freie Stimmen haben keine Lage zum Bild).
struct AudioPurpose
{
    const char *id;      // Schnittstelle (settings, update_settings, audio_outputs)
    const char *section; // Abschnitt in kern.ini
};
inline constexpr AudioPurpose kAudioPurposes[] = {{"video", "ton-video"}, {"aktionen", "ton-aktionen"}};
inline constexpr char kAudioPurposeVideo[] = "video";
inline constexpr char kAudioPurposeActions[] = "aktionen";
QStringList audioPurposeIds();
// Versatz in ms (Annahme nach Frage 6 des Plans P12, Empfehlung −500 bis +500, Schritt 1)
inline constexpr int kAudioOffsetMinMs = -500;
inline constexpr int kAudioOffsetMaxMs = 500;
// Längster Name eines Ausgangs (node.name)
inline constexpr int kAudioOutputMaxLength = 256;

struct AudioRoute
{
    QString output; // node.name, leer = kein Ausgang
    int offsetMs = 0;

    bool operator==(const AudioRoute &) const = default;
};
struct AudioRouteChange
{
    std::optional<QString> output;
    std::optional<int> offsetMs;

    bool isEmpty() const { return !output && !offsetMs; }
    bool operator==(const AudioRouteChange &) const = default;
};

struct CoreSettings
{
    int port = 0;
    QString homeAddress; // IPv4 mit Punkten, leer = nicht gesetzt
    // P10c, Abschnitt [obs]: standardmässig aus. Fehlt der Abschnitt, gelten diese Werte.
    bool obsEnabled = false;
    QString obsHost = {};
    int obsPort = kObsDefaultPort;
    // P12b b3: je Zweck (Kennung aus kAudioPurposes) ein Ausgang; fehlt ein Abschnitt, gilt
    // AudioRoute() (kein Ausgang, Versatz 0). Enthält immer alle Zwecke.
    QMap<QString, AudioRoute> audioRoutes = defaultAudioRoutes();
    // P13, Abschnitt [twitch]: standardmässig aus. Die Client-ID ist kein Geheimnis (Plan 2.2).
    bool twitchEnabled = false;
    QString twitchClientId = {};
    // P15 d2, Abschnitt [kamera-dienst]: standardmässig aus. Fehlt der Abschnitt, gelten diese Werte.
    bool cameraEnabled = false;
    QString cameraHost = {};
    int cameraPort = kCameraServiceDefaultPort;
    // P16 A12, Abschnitt [youtube]: standardmässig aus. Die Client-ID ist kein Geheimnis (wie bei
    // Twitch); youtubeQuota: Tagesgrenze des Kontingents in Einheiten (Plan P16, 6.).
    bool youtubeEnabled = false;
    QString youtubeClientId = {};
    int youtubeQuota = kYouTubeQuotaDefault;
    // P16 B6, Abschnitt [farbwahl]: Kosten der sechs Belohnungen und Halbwertszeit (Plan P16, 5.3).
    int colorVoteCost = kColorVoteDefaultCost;
    int colorVoteHalfLifeMinutes = kColorVoteDefaultHalfLifeMinutes;
    // P17 B1, [farbwahl] modus und runde_min: Durchlauf des Reglers (Plan P17, 3.1)
    ReglerMode colorMode = ReglerMode::Points;
    int colorCycleMinutes = kReglerCycleDefaultMinutes;
    // P17b-1, [farbwahl] farbton: fester Farbton im Modus «Fest» (validateReglerFixedHue)
    double colorFixedHue = kColorAreaDefaultHue;

    static QMap<QString, AudioRoute> defaultAudioRoutes();
    bool operator==(const CoreSettings &) const = default;
};

// Änderung einzelner Werte; nur angegebene ändern sich.
struct CoreSettingsChange
{
    std::optional<int> port;
    std::optional<QString> homeAddress;
    std::optional<bool> obsEnabled;
    std::optional<QString> obsHost;
    std::optional<int> obsPort;
    QMap<QString, AudioRouteChange> audioRoutes = {}; // P12b b3, je Zweck
    std::optional<bool> twitchEnabled = {};          // P13
    std::optional<QString> twitchClientId = {};
    std::optional<bool> cameraEnabled = {}; // P15 d2
    std::optional<QString> cameraHost = {};
    std::optional<int> cameraPort = {};
    std::optional<bool> youtubeEnabled = {}; // P16 A12
    std::optional<QString> youtubeClientId = {};
    std::optional<int> youtubeQuota = {};
    std::optional<int> colorVoteCost = {}; // P16 B6
    std::optional<int> colorVoteHalfLifeMinutes = {};
    std::optional<ReglerMode> colorMode = {}; // P17 B1
    std::optional<int> colorCycleMinutes = {};
    std::optional<double> colorFixedHue = {}; // P17b-1

    bool isEmpty() const
    {
        return !port && !homeAddress && !obsEnabled && !obsHost && !obsPort && audioRoutes.isEmpty()
               && !twitchEnabled && !twitchClientId && !cameraEnabled && !cameraHost && !cameraPort
               && !youtubeEnabled && !youtubeClientId && !youtubeQuota && !colorVoteCost
               && !colorVoteHalfLifeMinutes && !colorMode && !colorCycleMinutes && !colorFixedHue;
    }
};

// Standard: Port 8080 im Einsatz, 8081 in Arbeit (Entscheid 2026-11-03), Adresse leer.
CoreSettings defaultCoreSettings(Edition edition = buildEdition());
// <Ordner der Einstellungen>/kern.ini (configDir)
QString coreSettingsPath(Edition edition = buildEdition());

// Prüfungen; leer = gültig, sonst die Meldung auf Deutsch.
QString validatePort(int port);
// Leer ist erlaubt (dann trägt der Kern seit P10b innerhalb von 2 s die Adresse der Standardroute
// ein, sobald es eine gibt; HomeAddressWatcher).
// Sonst vier Zahlen 0 bis 255 mit Punkten, ohne führende Nullen; nicht 0.0.0.0, nicht
// 127.x.x.x, nicht Multicast (224 bis 239) und nicht reserviert (ab 240, auch 255.255.255.255).
QString validateHomeAddress(const QString &address);
// P10c: eigene Prüfung für OBS, weil validateHomeAddress 127.x ausschliesst und dort nur Adressen
// dieses PCs gelten. Leer ist erlaubt (nur solange die Verbindung aus ist), sonst ein Rechnername
// oder eine IPv4-Adresse: Buchstaben, Ziffern, Punkt, Bindestrich.
QString validateObsHost(const QString &host);
QString validateObsPort(int port);
// Passen die Werte zusammen? Eingeschaltet braucht es eine Adresse.
QString validateObsCombination(bool enabled, const QString &host);
// P12b b3: Name des Ausgangs (node.name): leer erlaubt (kein Ausgang), sonst höchstens
// kAudioOutputMaxLength Zeichen, ohne Steuerzeichen und ohne Leerzeichen am Anfang oder Ende.
QString validateAudioOutput(const QString &output);
QString validateAudioOffset(int offsetMs);
// P13: Client-ID von Twitch: leer erlaubt (nur solange Twitch aus ist), sonst höchstens
// kTwitchClientIdMaxLength Buchstaben und Ziffern.
inline constexpr int kTwitchClientIdMaxLength = 64;
QString validateTwitchClientId(const QString &clientId);
QString validateTwitchCombination(bool enabled, const QString &clientId);
// P15 d2: Kamera-Dienst; Adresse und Port nach denselben Regeln wie bei OBS, eigene Meldungen.
QString validateCameraHost(const QString &host);
QString validateCameraPort(int port);
QString validateCameraCombination(bool enabled, const QString &host);
// P16 A12: Client-ID von Google («…apps.googleusercontent.com»): leer erlaubt (nur solange YouTube
// aus ist), sonst höchstens kYouTubeClientIdMaxLength Buchstaben, Ziffern, «.», «-» und «_».
inline constexpr int kYouTubeClientIdMaxLength = 128;
QString validateYouTubeClientId(const QString &clientId);
QString validateYouTubeCombination(bool enabled, const QString &clientId);
QString validateYouTubeQuota(int quota);
// P16 B6: Kosten einer Belohnung der Farbwahl (Kanalpunkte) und Halbwertszeit in Minuten
// (kColorVoteMinHalfLifeMinutes bis kColorVoteMaxHalfLifeMinutes, colorvote.h).
inline constexpr int kColorVoteMinCost = 1;
inline constexpr int kColorVoteMaxCost = 1000000;
QString validateColorVoteCost(int cost);
QString validateColorVoteHalfLife(int minutes);
// P17 B1: Runde des Durchlaufs in Minuten (kReglerCycleMinMinutes bis kReglerCycleMaxMinutes)
QString validateColorCycle(int minutes);

// Text der Datei lesen bzw. schreiben. Fehlende Angaben gelten mit dem Standardwert; eine
// unbekannte Angabe, ein Abschnitt ausser [overlay-server], [obs], [twitch], [kamera-dienst],
// [youtube], [farbwahl] und denen aus kAudioPurposes, eine
// doppelte Angabe oder ein ungültiger Wert machen die Datei ungültig (false mit Meldung).
bool parseCoreSettings(const QByteArray &text, const CoreSettings &defaults, CoreSettings *settings,
                       QString *error);
QByteArray serializeCoreSettings(const CoreSettings &settings);

// IPv4-Adresse der Netzwerkkarte der Standardroute: Karte aus routeText (/proc/net/route), ihre
// Adressen von addressesOf; die erste IPv4-Adresse, die nicht 127.x.x.x und nicht 169.254.x.x
// ist. Leer, wenn es keine Standardroute oder keine solche Adresse gibt; *interface (falls nicht
// nullptr) bekommt die Karte, *reason den Grund, wenn leer.
QString homeAddressFromRoute(const QByteArray &routeText,
                             const std::function<QList<QHostAddress>(const QString &)> &addressesOf,
                             QString *interface = nullptr, QString *reason = nullptr);
// Dasselbe mit /proc/net/route und QNetworkInterface.
QString detectHomeAddress(QString *interface = nullptr, QString *reason = nullptr);

// P10, Punkt 78: IPv4-Adressen, die eine Netzwerkkarte dieses PCs gerade hat, ohne 127.x.x.x,
// sortiert (QNetworkInterface::allAddresses).
QStringList localIpv4Addresses();
// Meldung, wenn address (gültig nach validateHomeAddress, nicht leer) keine Adresse dieses PCs
// ist: «192.0.2.1 gehört nicht zu diesem PC. Adressen dieses PCs: 192.0.2.9.»; sonst leer.
QString checkLocalAddress(const QString &address, const QStringList &localAddresses);

// P10, Punkt 77: Name der umbenannten ungültigen Datei, kern.ini.ungueltig-<JJJJ-MM-TT_hh-mm-ss>.
QString invalidSettingsPath(const QString &path, const QDateTime &when);

// Einstellungen im Kern: lädt die Datei beim Start, füllt eine fehlende Adresse einmal aus der
// Standardroute und schreibt die Datei, nimmt Änderungen an (prüfen, atomar schreiben, erst dann
// übernehmen). Ist die Datei ungültig, gelten die Standardwerte, die Datei wird nicht
// überschrieben, und Änderungen werden abgewiesen, bis sie von Hand repariert oder mit
// resetInvalid() zurückgesetzt ist (P10, Punkt 77).
class CoreSettingsStore
{
public:
    using AddressDetector = std::function<QString(QString *interface, QString *reason)>;
    using LocalAddresses = std::function<QStringList()>;

    CoreSettingsStore(const QString &path, const CoreSettings &defaults,
                      AddressDetector detector = detectHomeAddress,
                      LocalAddresses localAddresses = localIpv4Addresses);

    // Beim Start des Kerns. *log bekommt die Protokollzeilen (Info), *warnings Warnungen.
    void load(QStringList *log, QStringList *warnings);

    QString path() const { return m_path; }
    CoreSettings settings() const { return m_settings; }
    // Meldung, wenn die Datei ungültig ist; sonst leer.
    QString fileError() const { return m_fileError; }

    // Ändert die angegebenen Werte (mindestens einer). false mit Meldung: ungültiger Wert,
    // Adresse gehört nicht zu diesem PC (Punkt 78), Datei ungültig oder nicht schreibbar; dann
    // gilt der alte Stand.
    bool change(std::optional<int> port, std::optional<QString> homeAddress, QString *error);
    bool change(const CoreSettingsChange &change, QString *error);
    // P10c: Prüft wie change(), ändert nichts. Leer = gültig. Das Passwort wird zuerst verschlüsselt,
    // die Einstellungen danach geändert; eine Abweisung muss also vorher feststehen.
    QString checkChange(const CoreSettingsChange &change) const;

    // Punkt 77: nur bei ungültiger Datei. Benennt sie in invalidSettingsPath(path, now) um,
    // schreibt eine neue mit den Standardwerten und trägt die Adresse im Heimnetz wieder aus der
    // Standardroute ein. *renamedTo bekommt den neuen Namen der alten Datei, *log die
    // Protokollzeilen. false mit Meldung: Datei gültig, Umbenennen oder Schreiben fehlgeschlagen
    // (dann gilt der alte Stand).
    bool resetInvalid(const QDateTime &now, QString *renamedTo, QStringList *log, QString *error);
    // P10b, Punkt 85: Ist die Datei gültig und die Adresse im Heimnetz leer, die Adresse der
    // Standardroute eintragen und die Datei schreiben. true, wenn eine Adresse eingetragen wurde
    // (*log bekommt die Zeile). Ohne Standardroute still false (der Kern fragt alle 2 s).
    bool fillMissingHomeAddress(QStringList *log);

private:
    // Neuer Stand aus der Änderung; std::nullopt mit Meldung, wenn sie abgewiesen wird.
    std::optional<CoreSettings> applied(const CoreSettingsChange &change, QString *error) const;
    bool write(const CoreSettings &settings, QString *error);
    // Adresse aus der Standardroute in *settings eintragen (Protokollzeile bzw. Warnung).
    bool fillHomeAddress(CoreSettings *settings, QStringList *log, QStringList *warnings);

    QString m_path;
    CoreSettings m_defaults;
    AddressDetector m_detector;
    LocalAddresses m_localAddresses;
    CoreSettings m_settings;
    QString m_fileError;
};

// P10b, Punkt 85: prüft alle intervalMs, ob die Adresse im Heimnetz leer ist, und trägt dann die
// Adresse der Standardroute ein (CoreSettingsStore::fillMissingHomeAddress), ohne Neustart.
// filled() kommt, wenn eine Adresse eingetragen wurde; der Kern startet dann den Server neu.
class HomeAddressWatcher : public QObject
{
    Q_OBJECT

public:
    static constexpr int kIntervalMs = 2000;

    HomeAddressWatcher(CoreSettingsStore *settings, int intervalMs = kIntervalMs,
                       QObject *parent = nullptr);
    // Einmal prüfen (sonst über den Zeitgeber); true, wenn eine Adresse eingetragen wurde.
    bool check();

signals:
    void filled(const QString &logLine);

private:
    CoreSettingsStore *m_settings;
};

} // namespace dss
