// dss-cli: Werkzeug ohne Fenster für den Handtest des Overlay-Modells (P04).
// Enthält keine Logik ausser dem Lesen der Befehlszeile und der Ausgabe; alles andere
// steckt in dss_common (OverlayStore). Gibt nie einen Token aus (CLAUDE.md Regel 12).
// Seit P07 (Entscheid 2): Solange der Kern läuft, ändert nur er die Overlay-Dateien. Anzeige-
// Befehle lesen dann nur (nichts wird geschrieben); Änderungs-Befehle nehmen die Sperre im
// Datenordner und brechen ab, wenn sie belegt ist.

#include "actionprotocol.h"
#include "browsersource.h"
#include "cameraprotocol.h"
#include "configpaths.h"
#include "coresession.h"
#include "coresettings.h"
#include "datalock.h"
#include "eventtypes.h"
#include "fontcatalog.h"
#include "overlaylive.h"
#include "overlaystore.h"
#if DSS_MEDIA_SIZE
#include "mediainfo.h"
#endif
#include "version.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTextStream>
#include <QThread>
#include <QUuid>

#include <functional>
#include <iterator>

namespace {

constexpr int kExitOk = 0;
constexpr int kExitError = 1;
constexpr int kExitUsage = 2;
constexpr int kExitLocked = 3;
constexpr int kExitCoreNotRunning = 4;

// Befehle, die nur anzeigen; alle anderen ändern den Datenordner.
const QStringList kReadOnlyCommands = {QStringLiteral("overlay-liste"), QStringLiteral("quelle-liste"),
                                       QStringLiteral("medien-liste")};
// Befehle für die Einstellungen des Kerns (P10-vor): ohne Datenordner und ohne Sperre.
const QStringList kSettingsCommands = {QStringLiteral("einstellungen"), QStringLiteral("einstellung-port"),
                                       QStringLiteral("einstellung-adresse"),
                                       QStringLiteral("einstellung-twitch-client-id")}; // P13
// Befehle für die Medienliste (P10b, Teil A 6): Nur der Kern schreibt medien.json; dss-cli
// schickt die Änderung an den laufenden Kern. Name → Anzahl Argumente.
const QList<std::pair<QString, int>> kMediaCommands = {
    {QStringLiteral("medium-umbenennen"), 2},       {QStringLiteral("medium-verschieben"), 2},
    {QStringLiteral("medium-loeschen"), 1},         {QStringLiteral("medien-ordner-anlegen"), 1},
    {QStringLiteral("medien-ordner-umbenennen"), 2}, {QStringLiteral("medien-ordner-verschieben"), 2},
    {QStringLiteral("medien-ordner-loeschen"), 1}};

// Laufzustand der Overlays (P14 d): gehen an den laufenden Kern, er hält ihn nur im Speicher.
const QStringList kLiveCommands = {QStringLiteral("live"), QStringLiteral("live-zeigen"),
                                   QStringLiteral("live-ausblenden")};

// Befehle des Aktionssystems (P14 b3): gehen an den laufenden Kern. Name → Anzahl Argumente
// (-1 = mindestens eines).
const QList<std::pair<QString, int>> kActionCommands = {
    {QStringLiteral("aktionen"), 0},       {QStringLiteral("aktion-setzen"), 1},
    {QStringLiteral("aktion-loeschen"), 1}, {QStringLiteral("aktion-test"), -1},
    {QStringLiteral("laeufe"), 0},         {QStringLiteral("warteschlange"), 2},
    {QStringLiteral("variablen"), 0},      {QStringLiteral("zuschauer-import"), 1}};

// Kamera-Dienst (P15 d2): gehen an den laufenden Kern, er reicht sie an den Dienst weiter.
const QStringList kCameraCommands = {QStringLiteral("kamera-status"), QStringLiteral("kamera-preset"),
                                     QStringLiteral("licht-preset"), QStringLiteral("kamera-aufruf")};
// Anfragen an den Dienst dauern bis 15 s (Wecken der Tiny 2, CameraServiceClient::Timing).
constexpr int kCameraTimeoutMs = 20000;

bool isActionCommand(const QString &command)
{
    return std::any_of(kActionCommands.begin(), kActionCommands.end(),
                       [&command](const auto &c) { return c.first == command; });
}

bool isMediaCommand(const QString &command)
{
    return std::any_of(kMediaCommands.begin(), kMediaCommands.end(),
                       [&command](const auto &c) { return c.first == command; });
}

QTextStream &out()
{
    static QTextStream stream(stdout);
    return stream;
}

QTextStream &err()
{
    static QTextStream stream(stderr);
    return stream;
}

const char *const kUsageTemplate =
    "Aufruf: dss-cli [--datenordner PFAD] [--verbindung PFAD] BEFEHL [ARGUMENTE]\n"
    "\n"
    "Befehle:\n"
    "  overlay-liste\n"
    "  overlay-neu NAME BREITE HOEHE\n"
    "  overlay-umbenennen ADRESSE NEUER_NAME [--adresse-mitaendern]\n"
    "  overlay-kopieren ADRESSE\n"
    "  overlay-loeschen ADRESSE\n"
    "  neuer-token ADRESSE [--ja]\n"
    "  quelle-liste ADRESSE\n"
    "  quelle-bild ADRESSE DATEI\n"
    "  quelle-video ADRESSE DATEI [--wiederholen] [--am-ende-anhalten]\n"
    "  quelle-text ADRESSE TEXT SCHRIFTDATEI\n"
    "  quelle-neu ADRESSE --art chat|hintergrund|farbflaeche\n"
    "  quelle-geometrie ADRESSE NR X Y BREITE HOEHE DREHUNG [--waagrecht-gespiegelt]\n"
    "                   [--senkrecht-gespiegelt]\n"
    "  medien-liste\n"
    "  medium-umbenennen DATEI NEUER_NAME\n"
    "  medium-verschieben DATEI ZIELORDNER\n"
    "  medium-loeschen DATEI\n"
    "  medien-ordner-anlegen ORDNER\n"
    "  medien-ordner-umbenennen ORDNER NEUER_NAME\n"
    "  medien-ordner-verschieben ORDNER ZIELORDNER\n"
    "  medien-ordner-loeschen ORDNER\n"
    "  einstellungen\n"
    "  einstellung-port PORT\n"
    "  einstellung-adresse ADRESSE\n"
    "  einstellung-twitch-client-id ID\n"
    "  live ADRESSE\n"
    "  live-zeigen ADRESSE NR[,NR…] [--verstecken|--umschalten] [--dauer MS] [--text TEXT]\n"
    "              [--bild BILD] [NAME=WERT …]\n"
    "  live-ausblenden ADRESSE [NR …]\n"
    "  ereignisse [--folgen] [--typ FILTER]\n"
    "  aktionen\n"
    "  aktion-setzen DATEI.json\n"
    "  aktion-loeschen AKTION\n"
    "  aktion-test AKTION [--echt] [ARG=WERT ...]\n"
    "  laeufe [--folgen]\n"
    "  warteschlange NAME anhalten|fortsetzen|leeren\n"
    "  variablen [--zaehlen]\n"
    "  zuschauer-import ORDNER [--endgueltig] [--ueberschreiben]\n"
    "  kamera-status\n"
    "  kamera-preset ID\n"
    "  licht-preset ID\n"
    "  kamera-aufruf METHODE PFAD [JSON]\n"
    "  probelauf-chat [--plattform twitch|youtube|beide] [--anzahl N] [--abstand MS]\n"
    "  youtube-status\n"
    "  farbwahl\n"
    "  farbwahl-zuruecksetzen\n"
    "  probelauf-farbe FARBE [PUNKTE] [--anzahl N] [--abstand MS]\n"
    "  farbwahl-modus kanalpunkte|automatisch|fest [--runde MIN] [--farbton GRAD]\n"
    "\n"
    "--wiederholen: Video am Ende wieder von vorne (ohne: nicht wiederholen).\n"
    "--am-ende-anhalten: letztes Bild am Ende stehen lassen (ohne beides: Quelle wird leer).\n"
    "quelle-bild und quelle-video: Grösse der Quelle = Grösse der Datei (Video: erstes Bild).\n"
    "quelle-neu --art chat: rechts unten 520x640 (kleinere Overlays: halbe Breite, ganze Höhe);\n"
    "--art hintergrund: ganzes Overlay, ganz hinten; --art farbflaeche: 664x384 mittig\n"
    "(kleinere Overlays: ganzes Overlay).\n"
    "NR: Nummer der Quelle aus quelle-liste (1 = ganz hinten).\n"
    "DREHUNG: Grad mit höchstens einer Nachkommastelle, 0 bis 359.9 (zum Beispiel 12.5).\n"
    "--waagrecht-gespiegelt, --senkrecht-gespiegelt: Inhalt im Kasten spiegeln (ohne: nicht\n"
    "gespiegelt). Breite und Höhe bleiben positiv.\n"
    "neuer-token: neuer Token für die Browserquelle (P10). Die alte Adresse funktioniert danach\n"
    "nicht mehr; dss-cli fragt vorher nach (--ja: ohne Rückfrage). Der Token wird nicht ausgegeben.\n"
    "Ohne --datenordner: Datenordner des Programms (~/.local/share/%1).\n"
    "overlay-liste und quelle-liste gehen immer. Alle anderen Befehle ändern Overlays und gehen\n"
    "nur, wenn der Kern angehalten ist (systemctl --user stop %2).\n"
    "einstellungen: Port und Adresse im Heimnetz des Kerns (kern.ini). Läuft der Kern, fragt dss-cli\n"
    "ihn; sonst liest es die Datei ~/.config/%1/kern.ini (nur lesen).\n"
    "einstellung-port, einstellung-adresse: ändern über den laufenden Kern (nur er schreibt die\n"
    "Datei). PORT 1024 bis 32767; ADRESSE IPv4 wie 192.0.2.9, \"\" = leer (der Kern trägt\n"
    "innerhalb von 2 s die Adresse der Standardroute ein, sobald es eine gibt); nur Adressen\n"
    "dieses PCs. Beides wirkt sofort (der Overlay-Server startet neu; in OBS dann die neue\n"
    "Adresse der Browserquelle eintragen).\n"
    "einstellung-twitch-client-id: Client-ID der App bei Twitch (Buchstaben und Ziffern, \"\" = leer,\n"
    "nur solange Twitch aus ist), über den laufenden Kern.\n"
    "medien-liste: alle Mediendateien mit Name, Ordner, Typ, Grösse und «verwendet in» (geht immer).\n"
    "Die übrigen medien- und medium-Befehle ändern die Medienliste über den laufenden Kern (nur er\n"
    "schreibt medien.json). DATEI: Nr aus medien-liste, Verweis media/… oder Name (eindeutig).\n"
    "ORDNER, ZIELORDNER: Pfad wie in medien-liste, zum Beispiel «Logos/Alt»; \"/\" = oberste Ebene.\n"
    "medien-ordner-anlegen legt den letzten Teil des Pfads an. Löschen eines Ordners: Inhalt kommt\n"
    "eine Ebene höher. medium-loeschen löscht nur Dateien, die keine Quelle verwendet.\n"
    "live, live-zeigen, live-ausblenden: Laufzustand eines Overlays über den laufenden Kern (wie\n"
    "ein Schritt des Chat-Bots, nur «jetzt», nie in der Overlay-Datei, nach einem Neustart weg).\n"
    "live zeigt ihn je Element. live-zeigen zeigt die Elemente NR (aus quelle-liste), mit\n"
    "--verstecken versteckt, mit --umschalten schaltet es um; --dauer: danach fällt der Laufzustand\n"
    "weg (ohne: bis live-ausblenden); --text ersetzt den Text der Textelemente, --bild das Bild der\n"
    "Bildelemente (media/… oder Adresse eines Profilbilds); NAME=WERT sind Argumente für die\n"
    "Platzhalter %NAME% im Text. live-ausblenden setzt die Elemente NR zurück (ohne NR: alle).\n"
    "ereignisse: Verlauf des Ereignisflusses im laufenden Kern (höchstens 200, nur im Speicher), eine\n"
    "JSON-Zeile je Ereignis. --folgen: danach neue Ereignisse, bis der Kern trennt (Ctrl+C beendet).\n"
    "--typ: genauer Typ wie twitch.chat_message oder Vorsilbe mit Punkt wie twitch.; mehrmals\n"
    "möglich; ohne: alle Typen. Verworfene Ereignisse (Ausgabe zu langsam) meldet dss-cli auf stderr.\n"
    "Aktionssystem (P14, über den laufenden Kern; nur er schreibt aktionen.json):\n"
    "aktionen: Hauptschalter, Zustand und alle Aktionen. aktion-setzen: Aktion aus einer JSON-Datei\n"
    "(Aufbau wie ein Eintrag in actions von aktionen.json) anlegen oder ersetzen. AKTION: Kennung oder\n"
    "Name (eindeutig). aktion-test: Probelauf (Twitch und OBS nur gemeldet), --echt wie ein echter\n"
    "Auslöser; ARG=WERT setzt Argumente wie user=Testname; zeigt danach die Schritte des Laufs.\n"
    "laeufe: letzte 200 Läufe (nur im Speicher); --folgen: danach neue, bis der Kern trennt.\n"
    "warteschlange: NAME «Standard» oder Name aus aktionen.json. variablen: Variablen für alle und je\n"
    "Zuschauer (Twitch-ID); --zaehlen: nur Anzahl Werte je Name.\n"
    "zuschauer-import: Zuschauer-Daten aus dem Export von Streamer.bot (ORDNER, meist\n"
    "<Datenordner>/import/export) übernehmen. Ohne --endgueltig nur Probelauf (schreibt nichts);\n"
    "--endgueltig sichert die betroffenen Dateien zuerst nach <Datenordner>/import/sicherung-<zeit>.\n"
    "Im Studio geänderte Werte bleiben, ausser mit --ueberschreiben. Der Bericht nennt nur Anzahlen\n"
    "und Namen von Variablen.\n"
    "Kamera-Dienst (P15, über den laufenden Kern; Schnittstelle in docs/09-kamera-dienst.md):\n"
    "kamera-status: Zustand der Verbindung, Meldung und letzter Stand des Dienstes (JSON).\n"
    "kamera-preset, licht-preset: Kamera- bzw. Licht-Preset ID abrufen.\n"
    "kamera-aufruf: Anfrage wie POST camera-presets/totale/recall oder PUT lights/all '{\"on\":\"toggle\"}';\n"
    "PFAD relativ zu /api/v1/ (oder mit /api/v1/ davor). Nur Anfragen aus der festen Liste des Kerns;\n"
    "die Antwort des Dienstes kommt als JSON.\n"
    "probelauf-chat (P16): nachgestellte Chat-Nachrichten für die Quelle «Chat», nur mit einem Kern,\n"
    "der mit --vorfuehrung läuft. Nichts geht an Twitch oder YouTube, das Aktionssystem übergeht sie.\n"
    "Twitch-Emotes, Emotes von BTTV, 7TV und FFZ (Namen nennt der Kern), ein GIF, lange Texte, am\n"
    "Ende eine gelöschte Nachricht und ein Timeout. YouTube-Nachrichten ohne Twitch-Emotes und GIF (gibt\n"
    "es dort nicht), mit Emoji. --plattform: Standard twitch, beide = abwechselnd; --anzahl: 1 bis 500\n"
    "(Standard 12); --abstand: ms zwischen zwei Nachrichten, 0 bis 60000 (Standard 1500).\n"
    "youtube-status (P16): Konto, Live-Chat und Kontingent des Tages der Anbindung an YouTube, über\n"
    "den laufenden Kern.\n"
    "Farbwahl mit Kanalpunkten (P16, über den laufenden Kern):\n"
    "farbwahl: Ziel, Punkte je Farbe, Belohnungen auf Twitch, Kosten, Halbwertszeit, Modus und Runde.\n"
    "farbwahl-zuruecksetzen: Punkte und Ziel leeren (ohne Rückfrage); Belohnungen bleiben.\n"
    "probelauf-farbe: nachgestellte Einlösungen für FARBE (rot, orange, gruen, tuerkis, blau, violett)\n"
    "mit je PUNKTE Kanalpunkten (ohne: Kosten aus kern.ini), --anzahl Mal (Standard 1, höchstens\n"
    "100) im --abstand MS (Standard 1000, 0 bis 60000). Nur mit dss-core --vorfuehrung; nichts geht\n"
    "nach Twitch (die Einlösungen tragen die Marke demo und werden nie erledigt).\n"
    "farbwahl-modus (P17): Regler nach Kanalpunkten, automatisch durch den Farbkreis oder fest auf einem\n"
    "Farbton; --runde: Minuten für eine Runde, 1 bis 10 (ohne: bleibt); --farbton (nur mit fest): Grad,\n"
    "0 bis 359.5 in Schritten von 0.5 (ohne: bleibt). Schreibt [farbwahl] in kern.ini über den Kern.\n"
    "Ohne --verbindung: Verbindung des Kerns dieser Version ($XDG_RUNTIME_DIR/%1/kern.sock).\n"
    "Exit-Code: 0 = erfolgreich, 1 = Fehler, 2 = falscher Aufruf, 3 = Kern läuft (Datenordner\n"
    "gesperrt), 4 = Kern läuft nicht (einstellung-port, einstellung-adresse, Medien ändern, live,\n"
    "ereignisse, Aktionssystem, Kamera-Dienst, probelauf-chat, youtube-status, Farbwahl,\n"
    "probelauf-farbe, farbwahl-modus).\n";

// Hilfe mit Datenordner und Einheit dieser Version (P10a, Teil B)
QString usageText()
{
    return QString::fromUtf8(kUsageTemplate).arg(dss::appDirName(), dss::coreUnitName());
}

struct Arguments
{
    QString dataDir;
    QString connection; // P10-vor: Verbindung zum Kern (nur Einstellungen)
    bool changeAddress = false;
    bool loop = false;
    bool holdAtEnd = false;
    bool flipHorizontal = false; // P09b
    bool flipVertical = false;   // P09b
    bool yes = false;            // P10: neuer-token ohne Rückfrage
    // P14 d: live-zeigen
    bool liveHide = false;
    bool liveToggle = false;
    std::optional<int> liveDurationMs;
    std::optional<QString> liveText;
    std::optional<QString> liveImage;
    bool follow = false;         // P13: ereignisse --folgen; P14 b3: laeufe --folgen
    QStringList eventTypes;      // P13: ereignisse --typ (mehrmals möglich)
    bool real = false;           // P14 b3: aktion-test --echt
    bool count = false;          // P14 b3: variablen --zaehlen
    bool importFinal = false;    // P14 z1b: zuschauer-import --endgueltig
    bool importOverwrite = false; // P14 z1b: zuschauer-import --ueberschreiben
    std::optional<QString> sourceKind; // P16 G2: quelle-neu --art chat|hintergrund
    // P16 A9: probelauf-chat --plattform, --anzahl, --abstand; P16 B9: probelauf-farbe --anzahl, --abstand
    std::optional<QString> demoPlatform;
    std::optional<QString> demoCount;
    std::optional<QString> demoIntervalMs;
    std::optional<QString> colorCycle; // P17 B1: farbwahl-modus --runde
    std::optional<QString> colorFixedHue; // P17b-1: farbwahl-modus fest --farbton
    QStringList positional; // Befehl und seine Argumente
};

// Eigene Auswertung statt QCommandLineParser, damit negative Zahlen («-100») als
// Argument und nicht als Option gelten.
bool parseArguments(const QStringList &args, Arguments *result, QString *error)
{
    for (qsizetype i = 1; i < args.size(); ++i) {
        const QString &a = args.at(i);
        if (a == QLatin1String("--datenordner")) {
            if (i + 1 >= args.size()) {
                *error = QStringLiteral("--datenordner braucht einen Pfad.");
                return false;
            }
            result->dataDir = args.at(++i);
        } else if (a == QLatin1String("--verbindung")) {
            if (i + 1 >= args.size()) {
                *error = QStringLiteral("--verbindung braucht einen Pfad.");
                return false;
            }
            result->connection = args.at(++i);
        } else if (a == QLatin1String("--adresse-mitaendern")) {
            result->changeAddress = true;
        } else if (a == QLatin1String("--wiederholen")) {
            result->loop = true;
        } else if (a == QLatin1String("--am-ende-anhalten")) {
            result->holdAtEnd = true;
        } else if (a == QLatin1String("--waagrecht-gespiegelt")) {
            result->flipHorizontal = true;
        } else if (a == QLatin1String("--senkrecht-gespiegelt")) {
            result->flipVertical = true;
        } else if (a == QLatin1String("--ja")) {
            result->yes = true;
        } else if (a == QLatin1String("--verstecken")) {
            result->liveHide = true;
        } else if (a == QLatin1String("--umschalten")) {
            result->liveToggle = true;
        } else if (a == QLatin1String("--dauer") || a == QLatin1String("--text") || a == QLatin1String("--bild")) {
            if (i + 1 >= args.size()) {
                *error = QStringLiteral("%1 braucht einen Wert.").arg(a);
                return false;
            }
            const QString value = args.at(++i);
            if (a == QLatin1String("--text")) {
                result->liveText = value;
            } else if (a == QLatin1String("--bild")) {
                result->liveImage = value;
            } else {
                bool ok = false;
                result->liveDurationMs = value.toInt(&ok);
                if (!ok) {
                    *error = QStringLiteral("--dauer «%1» ist keine ganze Zahl.").arg(value);
                    return false;
                }
            }
        } else if (a == QLatin1String("--art")) {
            if (i + 1 >= args.size()) {
                *error = QStringLiteral("--art braucht chat, hintergrund oder farbflaeche.");
                return false;
            }
            result->sourceKind = args.at(++i);
        } else if (a == QLatin1String("--folgen")) {
            result->follow = true;
        } else if (a == QLatin1String("--echt")) {
            result->real = true;
        } else if (a == QLatin1String("--zaehlen")) {
            result->count = true;
        } else if (a == QLatin1String("--endgueltig")) {
            result->importFinal = true;
        } else if (a == QLatin1String("--ueberschreiben")) {
            result->importOverwrite = true;
        } else if (a == QLatin1String("--typ")) {
            if (i + 1 >= args.size()) {
                *error = QStringLiteral("--typ braucht einen Filter.");
                return false;
            }
            result->eventTypes.append(args.at(++i));
        } else if (a == QLatin1String("--plattform") || a == QLatin1String("--anzahl")
                   || a == QLatin1String("--abstand")) {
            if (i + 1 >= args.size()) {
                *error = QStringLiteral("%1 braucht einen Wert.").arg(a);
                return false;
            }
            const QString value = args.at(++i);
            if (a == QLatin1String("--plattform"))
                result->demoPlatform = value;
            else if (a == QLatin1String("--anzahl"))
                result->demoCount = value;
            else
                result->demoIntervalMs = value;
        } else if (a == QLatin1String("--runde")) { // P17 B1
            if (i + 1 >= args.size()) {
                *error = QStringLiteral("--runde braucht einen Wert.");
                return false;
            }
            result->colorCycle = args.at(++i);
        } else if (a == QLatin1String("--farbton")) { // P17b-1
            if (i + 1 >= args.size()) {
                *error = QStringLiteral("--farbton braucht einen Wert.");
                return false;
            }
            result->colorFixedHue = args.at(++i);
        } else if (a.startsWith(QLatin1String("--"))) {
            *error = QStringLiteral("Unbekannte Option %1.").arg(a);
            return false;
        } else {
            result->positional.append(a);
        }
    }
    return true;
}

bool parseInt(const QString &text, const QString &what, int *value, QString *error)
{
    bool ok = false;
    *value = text.toInt(&ok);
    if (!ok)
        *error = QStringLiteral("%1 «%2» ist keine ganze Zahl.").arg(what, text);
    return ok;
}

// "12.5" → 125 Zehntelgrad. Ohne Umweg über Gleitkommazahlen.
bool parseRotation(const QString &text, int *tenths, QString *error)
{
    static const QRegularExpression pattern(QStringLiteral("^(\\d{1,3})(?:\\.(\\d))?$"));
    const QRegularExpressionMatch m = pattern.match(text);
    if (m.hasMatch()) {
        *tenths = m.captured(1).toInt() * 10 + (m.captured(2).isEmpty() ? 0 : m.captured(2).toInt());
        if (*tenths >= dss::kRotationMin && *tenths <= dss::kRotationMax)
            return true;
    }
    *error = QStringLiteral("Drehung «%1» ungültig, erlaubt sind 0 bis 359.9 Grad mit höchstens "
                            "einer Nachkommastelle.").arg(text);
    return false;
}

QString yesNo(bool value)
{
    return value ? QStringLiteral("ja") : QStringLiteral("nein");
}

// Spalte «Gespiegelt» (P09b): nein, waagrecht, senkrecht oder beide.
QString flipText(const dss::Source &s)
{
    if (s.flipHorizontal && s.flipVertical)
        return QStringLiteral("beide");
    if (s.flipHorizontal)
        return QStringLiteral("waagrecht");
    if (s.flipVertical)
        return QStringLiteral("senkrecht");
    return QStringLiteral("nein");
}

// Gibt eine Tabelle mit linksbündigen Spalten aus.
void printTable(const QList<QStringList> &rows)
{
    QList<qsizetype> widths;
    for (const QStringList &row : rows) {
        for (qsizetype c = 0; c < row.size(); ++c) {
            if (widths.size() <= c)
                widths.append(0);
            widths[c] = std::max(widths[c], row.at(c).size());
        }
    }
    for (const QStringList &row : rows) {
        QString line;
        for (qsizetype c = 0; c < row.size(); ++c) {
            line += c + 1 < row.size() ? row.at(c).leftJustified(widths.at(c) + 2) : row.at(c);
        }
        out() << line << '\n';
    }
}

class Cli
{
public:
    Cli(dss::OverlayStore *store, const Arguments &args)
        : m_store(store), m_args(args)
    {
    }

    int run()
    {
        const QString command = m_args.positional.value(0);
        const QStringList a = m_args.positional.mid(1);
        if (command != QLatin1String("overlay-umbenennen") && m_args.changeAddress)
            return usage(QStringLiteral("--adresse-mitaendern gilt nur für overlay-umbenennen."));
        if (command != QLatin1String("quelle-video") && m_args.loop)
            return usage(QStringLiteral("--wiederholen gilt nur für quelle-video."));
        if (command != QLatin1String("quelle-video") && m_args.holdAtEnd)
            return usage(QStringLiteral("--am-ende-anhalten gilt nur für quelle-video."));
        if (command != QLatin1String("neuer-token") && m_args.yes)
            return usage(QStringLiteral("--ja gilt nur für neuer-token."));
        if (command != QLatin1String("quelle-geometrie") && (m_args.flipHorizontal || m_args.flipVertical))
            return usage(QStringLiteral("--waagrecht-gespiegelt und --senkrecht-gespiegelt gelten nur für "
                                        "quelle-geometrie."));
        if (command != QLatin1String("quelle-neu") && m_args.sourceKind)
            return usage(QStringLiteral("--art gilt nur für quelle-neu."));
        if (m_args.liveHide || m_args.liveToggle || m_args.liveDurationMs || m_args.liveText || m_args.liveImage)
            return usage(QStringLiteral("--verstecken, --umschalten, --dauer, --text und --bild gelten nur für "
                                        "live-zeigen."));

        struct Command
        {
            const char *name;
            int argumentCount;
            std::function<int(const QStringList &)> run;
        };
        const QList<Command> commands = {
            {"overlay-liste", 0, [this](const QStringList &) { return listOverlays(); }},
            {"overlay-neu", 3, [this](const QStringList &x) { return createOverlay(x); }},
            {"overlay-umbenennen", 2, [this](const QStringList &x) { return renameOverlay(x); }},
            {"overlay-kopieren", 1, [this](const QStringList &x) { return copyOverlay(x); }},
            {"overlay-loeschen", 1, [this](const QStringList &x) { return removeOverlay(x); }},
            {"neuer-token", 1, [this](const QStringList &x) { return newToken(x); }},
            {"quelle-liste", 1, [this](const QStringList &x) { return listSources(x); }},
            {"quelle-bild", 2, [this](const QStringList &x) { return addMedia(x, dss::SourceKind::Image); }},
            {"quelle-video", 2, [this](const QStringList &x) { return addMedia(x, dss::SourceKind::Video); }},
            {"quelle-text", 3, [this](const QStringList &x) { return addText(x); }},
            {"quelle-geometrie", 7, [this](const QStringList &x) { return setGeometry(x); }},
            {"medien-liste", 0, [this](const QStringList &) { return listMedia(); }},
            // P16 G2
            {"quelle-neu", 1, [this](const QStringList &x) { return addKindSource(x); }},
        };
        for (const Command &c : commands) {
            if (command == QLatin1String(c.name)) {
                if (a.size() != c.argumentCount)
                    return usage(QStringLiteral("%1 erwartet %2 Argument(e), erhalten %3.")
                                     .arg(command).arg(c.argumentCount).arg(a.size()));
                return c.run(a);
            }
        }
        return usage(command.isEmpty() ? QStringLiteral("Befehl fehlt.")
                                       : QStringLiteral("Unbekannter Befehl %1.").arg(command));
    }

private:
    int usage(const QString &message)
    {
        err() << "Fehler: " << message << "\n\n" << usageText();
        return kExitUsage;
    }

    int fail(const QString &message)
    {
        err() << "Fehler: " << message << '\n';
        return kExitError;
    }

    const dss::Overlay *find(const QString &address, QString *error)
    {
        const dss::Overlay *overlay = m_store->overlayByAddress(address);
        if (!overlay)
            *error = QStringLiteral("Kein Overlay mit der Adresse «%1».").arg(address);
        return overlay;
    }

    int listOverlays()
    {
        const QList<dss::Overlay> overlays = m_store->overlays();
        if (overlays.isEmpty()) {
            out() << "Keine Overlays vorhanden.\n";
            return kExitOk;
        }
        // Reihenfolge und Ordner wie in der Liste des Fensters (liste.json, P08 Teil B).
        QList<QStringList> rows = {{QStringLiteral("Ordner"), QStringLiteral("Name"),
                                    QStringLiteral("Adresse"), QStringLiteral("Auflösung"),
                                    QStringLiteral("Quellen")}};
        const auto addRow = [&](const QString &folder, const QUuid &id) {
            const dss::Overlay *o = m_store->overlay(id);
            if (!o)
                return;
            rows.append({folder, o->name, o->address,
                         QStringLiteral("%1x%2").arg(o->width).arg(o->height),
                         QString::number(o->sources.size())});
        };
        for (const dss::ListEntry &e : m_store->layout().entries) {
            if (!e.isFolder) {
                addRow(QStringLiteral("–"), e.overlayId);
                continue;
            }
            for (const QUuid &id : e.folder.overlays)
                addRow(e.folder.name, id);
        }
        printTable(rows);
        return kExitOk;
    }

    int createOverlay(const QStringList &a)
    {
        QString error;
        int width = 0;
        int height = 0;
        if (!parseInt(a.at(1), QStringLiteral("BREITE"), &width, &error)
            || !parseInt(a.at(2), QStringLiteral("HOEHE"), &height, &error))
            return fail(error);
        const QUuid id = m_store->createOverlay(a.at(0), width, height, &error);
        if (id.isNull())
            return fail(error);
        const dss::Overlay *o = m_store->overlay(id);
        out() << QStringLiteral("Overlay «%1» angelegt: Adresse %2, %3x%4\n")
                     .arg(o->name, o->address).arg(o->width).arg(o->height);
        return kExitOk;
    }

    int renameOverlay(const QStringList &a)
    {
        QString error;
        const dss::Overlay *o = find(a.at(0), &error);
        if (!o)
            return fail(error);
        const QUuid id = o->id;
        const QString oldAddress = o->address;
        if (!m_store->renameOverlay(id, a.at(1), m_args.changeAddress, &error))
            return fail(error);
        o = m_store->overlay(id);
        if (o->address == oldAddress)
            out() << QStringLiteral("Overlay umbenannt in «%1», Adresse %2 (unverändert)\n")
                         .arg(o->name, o->address);
        else
            out() << QStringLiteral("Overlay umbenannt in «%1», Adresse %2 (vorher %3)\n")
                         .arg(o->name, o->address, oldAddress);
        return kExitOk;
    }

    int copyOverlay(const QStringList &a)
    {
        QString error;
        const dss::Overlay *o = find(a.at(0), &error);
        if (!o)
            return fail(error);
        const QUuid id = m_store->copyOverlay(o->id, &error);
        if (id.isNull())
            return fail(error);
        const dss::Overlay *copy = m_store->overlay(id);
        out() << QStringLiteral("Kopie «%1» angelegt: Adresse %2, %3 Quelle(n)\n")
                     .arg(copy->name, copy->address).arg(copy->sources.size());
        return kExitOk;
    }

    int removeOverlay(const QStringList &a)
    {
        QString error;
        const dss::Overlay *o = find(a.at(0), &error);
        if (!o)
            return fail(error);
        const QString name = o->name;
        const QString address = o->address;
        if (!m_store->removeOverlay(o->id, &error))
            return fail(error);
        out() << QStringLiteral("Overlay «%1» (Adresse %2) gelöscht\n").arg(name, address);
        return kExitOk;
    }

    // P10 (Teil A 8): dieselbe Rückfrage wie der Knopf «Neuer Token» im Fenster.
    int newToken(const QStringList &a)
    {
        QString error;
        const dss::Overlay *o = find(a.at(0), &error);
        if (!o)
            return fail(error);
        if (!m_args.yes) {
            out() << dss::newTokenQuestion() << " [j/N] ";
            out().flush();
            QTextStream in(stdin);
            const QString answer = in.readLine().trimmed().toLower();
            if (answer != QLatin1String("j") && answer != QLatin1String("ja")) {
                out() << "Abgebrochen, Token unverändert.\n";
                return kExitError;
            }
        }
        if (!m_store->newToken(o->id, &error))
            return fail(error);
        out() << QStringLiteral("Neuer Token für Overlay «%1» (Adresse %2). Die neue Adresse der "
                                "Browserquelle steht im Fenster, Dock «Steuerung».\n")
                     .arg(o->name, o->address);
        return kExitOk;
    }

    int listSources(const QStringList &a)
    {
        QString error;
        const dss::Overlay *o = find(a.at(0), &error);
        if (!o)
            return fail(error);
        if (o->sources.isEmpty()) {
            out() << QStringLiteral("Overlay «%1» hat keine Quellen.\n").arg(o->name);
            return kExitOk;
        }
        QList<QStringList> rows = {{QStringLiteral("Nr"), QStringLiteral("Art"),
                                    QStringLiteral("Sichtbar"), QStringLiteral("X"),
                                    QStringLiteral("Y"), QStringLiteral("Breite"),
                                    QStringLiteral("Höhe"), QStringLiteral("Drehung"),
                                    QStringLiteral("Gespiegelt"), QStringLiteral("Wiederholen"), QStringLiteral("Am Ende anhalten"),
                                    QStringLiteral("Lautstärke"), QStringLiteral("Stumm"), QStringLiteral("Name")}};
        for (qsizetype i = 0; i < o->sources.size(); ++i) {
            const dss::Source &s = o->sources.at(i);
            const bool video = s.kind == dss::SourceKind::Video;
            // P12b b6: Lautstärke und Stumm (Format 5), nur bei Video
            rows.append({QString::number(i + 1), dss::sourceKindName(s.kind), yesNo(s.visible),
                         QString::number(s.x), QString::number(s.y), QString::number(s.width),
                         QString::number(s.height), dss::rotationDisplay(s.rotation),
                         flipText(s), video ? yesNo(s.loop) : QStringLiteral("–"),
                         video ? yesNo(s.holdAtEnd) : QStringLiteral("–"),
                         video ? QStringLiteral("%1 %").arg(s.volume) : QStringLiteral("–"),
                         video ? yesNo(s.muted) : QStringLiteral("–"), s.name});
        }
        printTable(rows);
        return kExitOk;
    }

    // P10b, Teil A 6: Medienliste aus dem Datenordner (nur gelesen, abgeglichen mit media/ wie im
    // Kern; Ersatznamen für Dateien ohne Eintrag).
    int listMedia()
    {
        const dss::MediaLibrary &library = m_store->mediaLibrary();
        if (!m_store->mediaLibraryError().isEmpty())
            err() << "Fehler: " << m_store->mediaLibraryError() << " (Ersatznamen)\n";
        const QList<dss::MediaEntry> files = dss::mediaFilesInOrder(library);
        if (files.isEmpty() && library.folders.isEmpty()) {
            out() << "Keine Mediendateien vorhanden.\n";
            return kExitOk;
        }
        const dss::MediaUsages usages = m_store->mediaUsages();
        QList<QStringList> rows = {{QStringLiteral("Nr"), QStringLiteral("Name"),
                                    QStringLiteral("Ordner"), QStringLiteral("Typ"),
                                    QStringLiteral("Grösse"), QStringLiteral("Format"),
                                    QStringLiteral("Datei"), QStringLiteral("Verwendet in")}};
        QStringList problems;
        for (qsizetype i = 0; i < files.size(); ++i) {
            const dss::MediaEntry &e = files.at(i);
            const QString folder = dss::mediaFolderPath(library, e.folder);
            const QString codec = m_store->videoCodec(e.file);
            const QString used = dss::usageText(usages.value(e.file));
            rows.append({QString::number(i + 1), e.name, folder.isEmpty() ? QStringLiteral("/") : folder,
                         dss::mediaKindName(dss::mediaKindOf(e.file).value_or(dss::MediaKind::Image)),
                         dss::mediaSizeText(m_store->mediaBytes(e.file)),
                         codec.isEmpty() ? QStringLiteral("–") : codec, e.file,
                         used.isEmpty() ? QStringLiteral("ungenutzt") : used.mid(13)});
            if (const QString p = m_store->browserProblem(e.file); !p.isEmpty())
                problems.append(QStringLiteral("Nr %1: %2").arg(i + 1).arg(p));
        }
        printTable(rows);
        // Ordner ohne Dateien erscheinen sonst nirgends.
        QStringList empty;
        for (const dss::MediaFolder &f : library.folders) {
            const bool hasFiles = std::any_of(library.files.begin(), library.files.end(),
                                              [&f](const dss::MediaEntry &e) { return e.folder == f.id; });
            if (!hasFiles)
                empty.append(dss::mediaFolderPath(library, f.id));
        }
        empty.sort(Qt::CaseInsensitive);
        if (!empty.isEmpty())
            out() << "Ordner ohne Dateien: " << empty.join(QStringLiteral(", ")) << '\n';
        for (const QString &p : std::as_const(problems))
            out() << "Hinweis: " << p << '\n';
        return kExitOk;
    }

    int printAdded(const QUuid &overlayId, const QUuid &sourceId)
    {
        const dss::Overlay *o = m_store->overlay(overlayId);
        const int index = dss::sourceIndex(*o, sourceId);
        const dss::Source &s = o->sources.at(index);
        // P16: Chat hat zwei Schriften, Hintergrund keine Datei
        const QStringList files = dss::sourceMediaReferences(s);
        out() << QStringLiteral("Quelle %1 «%2» (%3) hinzugefügt").arg(index + 1).arg(s.name, dss::sourceKindName(s.kind));
        if (!files.isEmpty())
            out() << QStringLiteral(", Datei %1").arg(files.join(QStringLiteral(", ")));
        if (s.kind == dss::SourceKind::Video)
            out() << QStringLiteral(", Wiederholen %1, Am Ende anhalten %2")
                         .arg(yesNo(s.loop), yesNo(s.holdAtEnd));
        out() << QStringLiteral(", Grösse %1x%2").arg(s.width).arg(s.height);
        out() << '\n';
        return kExitOk;
    }

    int addMedia(const QStringList &a, dss::SourceKind kind)
    {
        QString error;
        const dss::Overlay *o = find(a.at(0), &error);
        if (!o)
            return fail(error);
        const QUuid overlayId = o->id;
        QString warning;
        const QUuid sourceId =
            kind == dss::SourceKind::Image
                ? m_store->addImageSource(overlayId, a.at(1), &error, &warning)
                : m_store->addVideoSource(overlayId, a.at(1), m_args.loop, &error, &warning,
                                          m_args.holdAtEnd);
        if (sourceId.isNull())
            return fail(error);
        if (!warning.isEmpty())
            err() << "Warnung: " << warning << '\n';
        return printAdded(overlayId, sourceId);
    }

    int addText(const QStringList &a)
    {
        QString error;
        const dss::Overlay *o = find(a.at(0), &error);
        if (!o)
            return fail(error);
        const QUuid overlayId = o->id;
        const QUuid sourceId = m_store->addTextSource(overlayId, a.at(1), a.at(2), &error);
        if (sourceId.isNull())
            return fail(error);
        return printAdded(overlayId, sourceId);
    }

    // P16 G2: quelle-neu ADRESSE --art chat|hintergrund, Standardlage wie im Fenster; der Chat
    // bekommt Be Vietnam Pro Regular und SemiBold in media/.
    // P17 G2: --art farbflaeche, 664x384 mittig (kleinere Overlays: ganzes Overlay), zuoberst.
    int addKindSource(const QStringList &a)
    {
        const QString kind = m_args.sourceKind.value_or(QString());
        if (kind != QLatin1String("chat") && kind != QLatin1String("hintergrund")
            && kind != QLatin1String("farbflaeche"))
            return usage(QStringLiteral("quelle-neu braucht --art chat, --art hintergrund oder "
                                        "--art farbflaeche."));
        QString error;
        const dss::Overlay *o = find(a.at(0), &error);
        if (!o)
            return fail(error);
        const QUuid overlayId = o->id;
        QUuid sourceId;
        if (kind == QLatin1String("chat"))
            sourceId = m_store->addChatSource(overlayId, dss::defaultTextFontFile(),
                                              dss::defaultChatNameFontFile(), &error);
        else if (kind == QLatin1String("hintergrund"))
            sourceId = m_store->addBackgroundSource(overlayId, &error);
        else
            sourceId = m_store->addColorAreaSource(overlayId, &error);
        if (sourceId.isNull())
            return fail(error);
        return printAdded(overlayId, sourceId);
    }

    int setGeometry(const QStringList &a)
    {
        QString error;
        const dss::Overlay *o = find(a.at(0), &error);
        if (!o)
            return fail(error);
        int number = 0, x = 0, y = 0, width = 0, height = 0, rotation = 0;
        if (!parseInt(a.at(1), QStringLiteral("NR"), &number, &error)
            || !parseInt(a.at(2), QStringLiteral("X"), &x, &error)
            || !parseInt(a.at(3), QStringLiteral("Y"), &y, &error)
            || !parseInt(a.at(4), QStringLiteral("BREITE"), &width, &error)
            || !parseInt(a.at(5), QStringLiteral("HOEHE"), &height, &error)
            || !parseRotation(a.at(6), &rotation, &error))
            return fail(error);
        if (number < 1 || number > o->sources.size())
            return fail(QStringLiteral("Quelle Nr. %1 gibt es nicht, das Overlay hat %2 Quelle(n).")
                            .arg(number).arg(o->sources.size()));
        const QUuid overlayId = o->id;
        const QUuid sourceId = o->sources.at(number - 1).id;
        // Lage, Grösse, Drehung und Spiegeln zusammen (P09b): alles oder nichts.
        dss::SourceChanges c;
        c.x = x;
        c.y = y;
        c.width = width;
        c.height = height;
        c.rotation = rotation;
        c.flipHorizontal = m_args.flipHorizontal;
        c.flipVertical = m_args.flipVertical;
        if (!m_store->updateSource(overlayId, sourceId, c, &error))
            return fail(error);
        const dss::Overlay *changed = m_store->overlay(overlayId);
        out() << QStringLiteral("Quelle %1: X %2, Y %3, Breite %4, Höhe %5, Drehung %6, gespiegelt %7\n")
                     .arg(number).arg(x).arg(y).arg(width).arg(height)
                     .arg(dss::rotationDisplay(rotation), flipText(changed->sources.at(number - 1)));
        return kExitOk;
    }

    dss::OverlayStore *m_store;
    Arguments m_args;
};

void printSettings(const dss::CoreSettings &s, const QString &file, const QString &origin)
{
    printTable({{QStringLiteral("Port"), QStringLiteral("%1 (erlaubt %2 bis %3)")
                                             .arg(s.port).arg(dss::kPortMin).arg(dss::kPortMax)},
                {QStringLiteral("Adresse im Heimnetz"),
                 s.homeAddress.isEmpty() ? QStringLiteral("leer") : s.homeAddress},
                {QStringLiteral("Twitch-Client-ID"), // P13
                 s.twitchClientId.isEmpty() ? QStringLiteral("leer") : s.twitchClientId},
                {QStringLiteral("Datei"), file},
                {QStringLiteral("Quelle"), origin}});
}

// Einstellungen des Kerns anzeigen oder ändern (P10-vor, Teil A 3). Nur der Kern schreibt
// kern.ini; ohne laufenden Kern zeigt dss-cli die Datei nur an.
int runSettings(const Arguments &args)
{
    const QString command = args.positional.first();
    const QStringList a = args.positional.mid(1);
    const int expected = command == QLatin1String("einstellungen") ? 0 : 1;
    if (a.size() != expected) {
        err() << "Fehler: " << QStringLiteral("%1 erwartet %2 Argument(e), erhalten %3.")
                                   .arg(command).arg(expected).arg(a.size())
              << "\n\n" << usageText();
        return kExitUsage;
    }
    dss::SettingsUpdate update;
    if (command == QLatin1String("einstellung-port")) {
        int port = 0;
        QString error;
        if (!parseInt(a.at(0), QStringLiteral("PORT"), &port, &error)) {
            err() << "Fehler: " << error << '\n';
            return kExitError;
        }
        update.port = port;
    } else if (command == QLatin1String("einstellung-adresse")) {
        update.homeAddress = a.at(0);
    } else if (command == QLatin1String("einstellung-twitch-client-id")) {
        update.twitchClientId = a.at(0);
    }

    const QString socketPath = args.connection.isEmpty() ? dss::defaultConnectionPath() : args.connection;
    dss::CoreSession session;
    QString error;
    bool notRunning = false;
    if (!session.open(socketPath, QStringLiteral("dss-cli"), &error, &notRunning)) {
        if (!notRunning) {
            err() << "Fehler: " << error << '\n';
            return kExitError;
        }
        if (expected == 1) {
            err() << "Fehler: " << error << ".\n"
                  << "Die Einstellungen ändert nur der Kern. Kern starten:  systemctl --user start "
                  << dss::coreUnitName() << '\n';
            return kExitCoreNotRunning;
        }
        // Kern läuft nicht: Datei nur lesen.
        const QString path = dss::coreSettingsPath();
        const dss::CoreSettings defaults = dss::defaultCoreSettings();
        QFile file(path);
        if (!file.exists()) {
            printSettings(defaults, path, QStringLiteral("Standardwerte, Kern läuft nicht, Datei fehlt "
                                                         "(legt der Kern beim Start an)"));
            return kExitOk;
        }
        dss::CoreSettings s;
        if (!file.open(QIODevice::ReadOnly)) {
            err() << "Fehler: " << path << " nicht lesbar (" << file.errorString() << ")\n";
            return kExitError;
        }
        if (!dss::parseCoreSettings(file.readAll(), defaults, &s, &error)) {
            err() << "Fehler: " << path << " ungültig: " << error << '\n';
            return kExitError;
        }
        printSettings(s, path, QStringLiteral("Datei, Kern läuft nicht"));
        return kExitOk;
    }

    if (expected == 0) {
        const std::optional<dss::SettingsInfo> info = session.getSettings(&error);
        if (!info) {
            err() << "Fehler: " << error << '\n';
            return kExitError;
        }
        printSettings(info->settings, info->file, QStringLiteral("Kern"));
        if (!info->error.isEmpty()) {
            err() << "Fehler in der Datei: " << info->error << '\n';
            return kExitError;
        }
        return kExitOk;
    }
    const std::optional<dss::ChangeResult> result = session.updateSettings(update, &error);
    if (!result) {
        err() << "Fehler: " << error << '\n';
        return kExitError;
    }
    if (!result->ok) {
        err() << "Fehler: " << result->message << '\n';
        return kExitError;
    }
    const std::optional<dss::SettingsInfo> info = session.getSettings(&error);
    if (!info) {
        err() << "Fehler: " << error << '\n';
        return kExitError;
    }
    if (update.twitchClientId) { // P13
        out() << QStringLiteral("Twitch-Client-ID: %1\n")
                     .arg(info->settings.twitchClientId.isEmpty() ? QStringLiteral("leer")
                                                                  : info->settings.twitchClientId)
              << "Gespeichert in " << info->file << ".\n";
        return kExitOk;
    }
    if (update.port)
        out() << QStringLiteral("Port: %1\n").arg(info->settings.port);
    else
        out() << QStringLiteral("Adresse im Heimnetz: %1\n")
                     .arg(info->settings.homeAddress.isEmpty() ? QStringLiteral("leer")
                                                               : info->settings.homeAddress);
    out() << "Gespeichert in " << info->file << "; der Overlay-Server startet mit den neuen Werten neu.\n";
    return kExitOk;
}

// Änderung der Medienliste über den laufenden Kern (P10b, Teil A 6).
int runMedia(const Arguments &args)
{
    const QString command = args.positional.first();
    const QStringList a = args.positional.mid(1);
    const int expected = std::find_if(kMediaCommands.begin(), kMediaCommands.end(),
                                      [&command](const auto &c) { return c.first == command; })->second;
    if (a.size() != expected) {
        err() << "Fehler: " << QStringLiteral("%1 erwartet %2 Argument(e), erhalten %3.")
                                   .arg(command).arg(expected).arg(a.size())
              << "\n\n" << usageText();
        return kExitUsage;
    }
    const QString socketPath = args.connection.isEmpty() ? dss::defaultConnectionPath() : args.connection;
    dss::CoreSession session;
    QString error;
    bool notRunning = false;
    if (!session.open(socketPath, QStringLiteral("dss-cli"), &error, &notRunning)) {
        err() << "Fehler: " << error << ".\n";
        if (!notRunning)
            return kExitError;
        err() << "Die Medienliste ändert nur der Kern. Kern starten:  systemctl --user start "
              << dss::coreUnitName() << '\n';
        return kExitCoreNotRunning;
    }
    const std::optional<dss::MediaListData> list = session.getMediaList(&error);
    if (!list) {
        err() << "Fehler: " << error << '\n';
        return kExitError;
    }
    // Pfade und Namen auflösen wie in medien-liste (dieselben Funktionen)
    dss::MediaLibrary library;
    library.folders = list->folders;
    for (const dss::MediaFileData &f : list->files)
        library.files.append(f.entry);
    const auto fail = [](const QString &message) {
        err() << "Fehler: " << message << '\n';
        return kExitError;
    };
    dss::ChangeRequest r;
    QString done;
    const auto folderArg = [&](const QString &path, QUuid *id) {
        const std::optional<QUuid> found = dss::findMediaFolder(library, path, &error);
        if (found)
            *id = *found;
        return found.has_value();
    };
    if (command == QLatin1String("medium-umbenennen") || command == QLatin1String("medium-verschieben")
        || command == QLatin1String("medium-loeschen")) {
        r.file = dss::findMediaFile(library, a.at(0), &error);
        if (r.file.isEmpty())
            return fail(error);
        const QString oldName = library.entry(r.file)->name;
        if (command == QLatin1String("medium-umbenennen")) {
            r.type = QString::fromLatin1(dss::msg::kRenameMedia);
            r.name = a.at(1);
            done = QStringLiteral("«%1» heisst jetzt «%2».").arg(oldName, a.at(1));
        } else if (command == QLatin1String("medium-verschieben")) {
            r.type = QString::fromLatin1(dss::msg::kMoveMedia);
            if (!folderArg(a.at(1), &r.folderId))
                return fail(error);
            done = QStringLiteral("«%1» liegt jetzt in «%2».")
                       .arg(oldName, r.folderId.isNull() ? QStringLiteral("/") : a.at(1));
        } else {
            r.type = QString::fromLatin1(dss::msg::kRemoveMedia);
            done = QStringLiteral("«%1» (%2) gelöscht.").arg(oldName, r.file);
        }
    } else if (command == QLatin1String("medien-ordner-anlegen")) {
        r.type = QString::fromLatin1(dss::msg::kCreateMediaFolder);
        QString path = a.at(0).trimmed();
        while (path.endsWith(QLatin1Char('/')))
            path.chop(1);
        const qsizetype slash = path.lastIndexOf(QLatin1Char('/'));
        r.name = path.mid(slash + 1);
        if (!folderArg(slash < 0 ? QString() : path.left(slash), &r.parentId))
            return fail(error);
        done = QStringLiteral("Ordner «%1» angelegt.").arg(path);
    } else {
        if (!folderArg(a.at(0), &r.folderId))
            return fail(error);
        if (r.folderId.isNull())
            return fail(QStringLiteral("Die oberste Ebene ist kein Ordner."));
        if (command == QLatin1String("medien-ordner-umbenennen")) {
            r.type = QString::fromLatin1(dss::msg::kRenameMediaFolder);
            r.name = a.at(1);
            done = QStringLiteral("Ordner «%1» heisst jetzt «%2».").arg(a.at(0), a.at(1));
        } else if (command == QLatin1String("medien-ordner-verschieben")) {
            r.type = QString::fromLatin1(dss::msg::kMoveMediaFolder);
            if (!folderArg(a.at(1), &r.parentId))
                return fail(error);
            done = QStringLiteral("Ordner «%1» liegt jetzt in «%2».")
                       .arg(a.at(0), r.parentId.isNull() ? QStringLiteral("/") : a.at(1));
        } else {
            r.type = QString::fromLatin1(dss::msg::kRemoveMediaFolder);
            done = QStringLiteral("Ordner «%1» gelöscht, sein Inhalt liegt eine Ebene höher.").arg(a.at(0));
        }
    }
    const std::optional<dss::ChangeResult> result = session.change(r, &error);
    if (!result)
        return fail(error);
    if (!result->ok)
        return fail(result->message);
    out() << done << '\n';
    return kExitOk;
}

// P14 d: Laufzustand über den laufenden Kern (live, live-zeigen, live-ausblenden).
int runLive(const Arguments &args)
{
    const QString command = args.positional.first();
    const QStringList a = args.positional.mid(1);
    const auto usageError = [](const QString &message) {
        err() << "Fehler: " << message << "\n\n" << usageText();
        return kExitUsage;
    };
    const auto fail = [](const QString &message) {
        err() << "Fehler: " << message << '\n';
        return kExitError;
    };
    const bool show = command == QLatin1String("live-zeigen");
    if (!show && (args.liveHide || args.liveToggle || args.liveDurationMs || args.liveText || args.liveImage))
        return usageError(QStringLiteral("--verstecken, --umschalten, --dauer, --text und --bild gelten nur für "
                                         "live-zeigen."));
    if (args.liveHide && args.liveToggle)
        return usageError(QStringLiteral("--verstecken und --umschalten schliessen sich aus."));
    if (a.isEmpty() || (command == QLatin1String("live") && a.size() != 1) || (show && a.size() < 2))
        return usageError(QStringLiteral("%1: falsche Anzahl Argumente.").arg(command));
    const QString socketPath = args.connection.isEmpty() ? dss::defaultConnectionPath() : args.connection;
    dss::CoreSession session;
    QString error;
    bool notRunning = false;
    if (!session.open(socketPath, QStringLiteral("dss-cli"), &error, &notRunning)) {
        err() << "Fehler: " << error << ".\n";
        if (!notRunning)
            return kExitError;
        err() << "Den Laufzustand hält nur der Kern. Kern starten:  systemctl --user start "
              << dss::coreUnitName() << '\n';
        return kExitCoreNotRunning;
    }
    // Laufzustand kommt nach hello (vor den Antworten auf die Anfragen unten)
    const std::optional<QJsonObject> liveMessage = session.waitFor(QString::fromLatin1(dss::msg::kOverlayLive), &error);
    QList<dss::OverlayLiveInfo> live;
    if (!liveMessage || !dss::parseOverlayLive(*liveMessage, &live, &error))
        return fail(error);
    const std::optional<dss::OverlayListData> list = session.getOverlayList(&error);
    if (!list)
        return fail(error);
    const auto summary = std::find_if(list->overlays.cbegin(), list->overlays.cend(),
                                      [&a](const dss::OverlaySummary &s) { return s.address == a.at(0); });
    if (summary == list->overlays.cend())
        return fail(QStringLiteral("Kein Overlay mit der Adresse «%1» (overlay-liste zeigt die Adressen).").arg(a.at(0)));
    const std::optional<dss::Overlay> overlay = session.getOverlay(summary->id, &error);
    if (!overlay)
        return fail(error);
    // NR wie quelle-liste: 1 = ganz hinten
    const auto sourceOf = [&overlay](const QString &text, QUuid *id, QString *problem) {
        bool ok = false;
        const int nr = text.toInt(&ok);
        if (!ok || nr < 1 || nr > overlay->sources.size()) {
            *problem = QStringLiteral("NR «%1» ungültig, das Overlay hat %2 Quellen.").arg(text).arg(overlay->sources.size());
            return false;
        }
        *id = overlay->sources.at(nr - 1).id;
        return true;
    };

    if (command == QLatin1String("live")) {
        dss::LiveElements elements;
        for (const dss::OverlayLiveInfo &info : std::as_const(live)) {
            if (info.overlayId == overlay->id)
                elements = info.elements;
        }
        if (elements.isEmpty()) {
            out() << "Kein Laufzustand in «" << overlay->name << "».\n";
            return kExitOk;
        }
        QList<QStringList> rows = {{QStringLiteral("Nr"), QStringLiteral("Name"), QStringLiteral("Jetzt"),
                                    QStringLiteral("Text"), QStringLiteral("Bild")}};
        for (qsizetype i = 0; i < overlay->sources.size(); ++i) {
            const dss::Source &s = overlay->sources.at(i);
            const auto e = elements.constFind(s.id);
            if (e == elements.constEnd())
                continue;
            QString text = e->text ? *e->text : QStringLiteral("–");
            text.replace(QLatin1Char('\n'), QLatin1Char(' '));
            rows.append({QString::number(i + 1), s.name, dss::liveStateText(*e, e->remainingMs), text,
                         e->image.isEmpty() ? QStringLiteral("–") : e->image});
        }
        printTable(rows);
        return kExitOk;
    }

    std::optional<dss::ChangeResult> result;
    if (show) {
        dss::LiveSetRequest r;
        r.overlayId = overlay->id;
        r.mode = args.liveHide ? dss::LiveMode::Hide : args.liveToggle ? dss::LiveMode::Toggle : dss::LiveMode::Show;
        r.durationMs = args.liveDurationMs.value_or(0);
        for (const QString &nr : a.at(1).split(QLatin1Char(','))) {
            dss::LiveElementRequest e;
            if (!sourceOf(nr.trimmed(), &e.source, &error))
                return fail(error);
            const dss::Source &s = overlay->sources.at(dss::sourceIndex(*overlay, e.source));
            if (args.liveText && s.kind == dss::SourceKind::Text)
                e.text = *args.liveText;
            if (args.liveImage && s.kind == dss::SourceKind::Image)
                e.image = *args.liveImage;
            r.elements.append(e);
        }
        for (const QString &pair : a.mid(2)) {
            const qsizetype eq = pair.indexOf(QLatin1Char('='));
            if (eq <= 0)
                return usageError(QStringLiteral("Argument «%1» hat nicht die Form NAME=WERT.").arg(pair));
            r.arguments.insert(pair.left(eq), pair.mid(eq + 1));
        }
        result = session.request(dss::liveSetMessage(r), &error);
    } else {
        dss::LiveResetRequest r;
        r.overlayId = overlay->id;
        for (const QString &nr : a.mid(1)) {
            QUuid id;
            if (!sourceOf(nr, &id, &error))
                return fail(error);
            r.sources.append(id);
        }
        result = session.request(dss::liveResetMessage(r), &error);
    }
    if (!result)
        return fail(error);
    if (!result->ok)
        return fail(result->message);
    if (!result->warning.isEmpty())
        err() << "Hinweis: " << result->warning << '\n';
    out() << (show ? QStringLiteral("Laufzustand gesetzt in «%1».") : QStringLiteral("Laufzustand zurückgesetzt in «%1»."))
                         .arg(overlay->name)
          << '\n';
    return kExitOk;
}

// Ereignisse aus dem laufenden Kern (P13, Plan 1.5): Werkzeug für den Handtest ohne Bildschirmfoto.
int runEvents(const Arguments &args)
{
    if (args.positional.size() != 1) {
        err() << "Fehler: ereignisse erwartet keine Argumente.\n\n" << usageText();
        return kExitUsage;
    }
    QStringList filters = args.eventTypes;
    for (const QString &filter : std::as_const(filters)) {
        if (!dss::events::isValidFilter(filter)) {
            err() << "Fehler: Unbekannter Ereignistyp «" << filter
                  << "» (genauer Typ oder Vorsilbe mit Punkt, zum Beispiel «twitch.»).\n\n" << usageText();
            return kExitUsage;
        }
    }
    if (filters.isEmpty())
        filters = dss::events::eventTypeNames();

    const QString socketPath = args.connection.isEmpty() ? dss::defaultConnectionPath() : args.connection;
    dss::CoreSession session;
    QString error;
    bool notRunning = false;
    if (!session.open(socketPath, QStringLiteral("dss-cli"), &error, &notRunning)) {
        err() << "Fehler: " << error << ".\n";
        if (!notRunning)
            return kExitError;
        err() << "Die Ereignisse kennt nur der laufende Kern. Kern starten:  systemctl --user start "
              << dss::coreUnitName() << '\n';
        return kExitCoreNotRunning;
    }
    const std::optional<QList<dss::events::Event>> history = session.subscribeEvents(filters, &error);
    if (!history) {
        err() << "Fehler: " << error << '\n';
        return kExitError;
    }
    const auto print = [](const dss::events::Event &event) {
        out() << QJsonDocument(dss::events::eventToJson(event)).toJson(QJsonDocument::Compact) << '\n';
        out().flush();
    };
    for (const dss::events::Event &event : *history)
        print(event);
    if (!args.follow)
        return kExitOk;
    for (;;) {
        const std::optional<QJsonObject> message = session.nextEventMessage(&error);
        if (!message) {
            err() << "Fehler: " << error << '\n';
            return kExitError;
        }
        if (dss::messageType(*message) == QLatin1String(dss::msg::kEventsDropped)) {
            qint64 count = 0;
            if (dss::parseEventsDropped(*message, &count, &error))
                err() << "Hinweis: " << count << " Ereignisse verworfen (Ausgabe zu langsam).\n";
            err().flush();
            continue;
        }
        dss::events::Event event;
        if (!dss::parseEventMessage(*message, &event, &error)) {
            err() << "Fehler: " << error << '\n';
            return kExitError;
        }
        print(event);
    }
}

// --- Aktionssystem (P14 b3) ---

QString runLine(const dss::actions::RunRecord &r)
{
    const QDateTime when = (r.startedAt.isValid() ? r.startedAt : r.queuedAt).toLocalTime();
    QString state = dss::actions::runStateKey(r.state);
    if (r.state == dss::actions::RunState::Running)
        state += QStringLiteral(" %1 von %2").arg(r.stepIndex).arg(r.stepCount);
    return QStringLiteral("%1  %2%3  %4  %5%6")
        .arg(when.toString(QStringLiteral("HH:mm:ss")), r.actionName, r.dryRun ? QStringLiteral(" (Probelauf)") : QString(),
             r.triggerType, state, r.message.isEmpty() ? QString() : QStringLiteral(": ") + r.message);
}

int runActions(const Arguments &args)
{
    const QString command = args.positional.first();
    const QStringList a = args.positional.mid(1);
    const int expected = std::find_if(kActionCommands.begin(), kActionCommands.end(),
                                      [&command](const auto &c) { return c.first == command; })->second;
    if ((expected >= 0 && a.size() != expected) || (expected < 0 && a.isEmpty())) {
        err() << "Fehler: " << QStringLiteral("%1: falsche Anzahl Argumente (%2).").arg(command).arg(a.size())
              << "\n\n" << usageText();
        return kExitUsage;
    }
    if ((args.real && command != QLatin1String("aktion-test")) || (args.count && command != QLatin1String("variablen"))
        || (args.follow && command != QLatin1String("laeufe"))
        || ((args.importFinal || args.importOverwrite) && command != QLatin1String("zuschauer-import"))) {
        err() << "Fehler: --echt gilt nur für aktion-test, --zaehlen nur für variablen, --folgen für laeufe "
                 "und ereignisse, --endgueltig und --ueberschreiben nur für zuschauer-import.\n\n" << usageText();
        return kExitUsage;
    }
    const auto fail = [](const QString &message) {
        err() << "Fehler: " << message << '\n';
        return kExitError;
    };
    const QString socketPath = args.connection.isEmpty() ? dss::defaultConnectionPath() : args.connection;
    // Der Import liest und schreibt alle Zuschauer-Daten auf einmal: längere Zeitgrenze
    dss::CoreSession session(command == QLatin1String("zuschauer-import") ? 30000 : 3000);
    QString error;
    bool notRunning = false;
    if (!session.open(socketPath, QStringLiteral("dss-cli"), &error, &notRunning)) {
        err() << "Fehler: " << error << ".\n";
        if (!notRunning)
            return kExitError;
        err() << "Das Aktionssystem läuft im Kern. Kern starten:  systemctl --user start "
              << dss::coreUnitName() << '\n';
        return kExitCoreNotRunning;
    }
    // Nach hello schickt der Kern actions_config und actions_status
    const std::optional<QJsonObject> configMessage = session.waitForMessage(QString::fromLatin1(dss::msg::kActionsConfig), &error);
    if (!configMessage)
        return fail(error);
    dss::ActionsConfigInfo info;
    if (!dss::parseActionsConfig(*configMessage, &info, &error))
        return fail(error);
    const dss::actions::ActionsConfig config = info.config.value_or(dss::actions::ActionsConfig());

    // Antwort change_result auswerten; true = ok
    const auto changeOk = [&](const std::optional<QJsonObject> &reply, dss::ChangeResult *r) {
        if (!reply)
            return false;
        if (!dss::parseChangeResult(*reply, r, &error))
            return false;
        if (!r->ok)
            error = r->message;
        return r->ok;
    };
    const auto findAction = [&](const QString &text) -> const dss::actions::Action * {
        const QUuid id = QUuid::fromString(text);
        const dss::actions::Action *found = nullptr;
        for (const dss::actions::Action &action : config.actions) {
            if ((!id.isNull() && action.id == id) || action.name == text) {
                if (found) {
                    error = QStringLiteral("Name «%1» ist nicht eindeutig, Kennung angeben").arg(text);
                    return nullptr;
                }
                found = &action;
            }
        }
        if (!found)
            error = QStringLiteral("Keine Aktion «%1»").arg(text);
        return found;
    };
    const QString changeResult = QString::fromLatin1(dss::msg::kChangeResult);

    if (command == QLatin1String("aktionen")) {
        if (!info.fileError.isEmpty())
            return fail(info.fileError);
        const std::optional<QJsonObject> statusMessage = session.waitForMessage(QString::fromLatin1(dss::msg::kActionsStatus), &error);
        dss::ActionsStatus status;
        if (!statusMessage || !dss::parseActionsStatus(*statusMessage, &status, &error))
            return fail(error);
        out() << "Chat-Bot: " << (config.enabled ? "an" : "aus") << " (" << status.message << ")\n";
        QList<QStringList> rows{{QStringLiteral("Nr"), QStringLiteral("Name"), QStringLiteral("Gruppe"), QStringLiteral("Aktiv"),
                                 QStringLiteral("Auslöser"), QStringLiteral("Schritte"), QStringLiteral("Kennung")}};
        int nr = 0;
        for (const dss::actions::Action &action : config.actions) {
            int steps = 0;
            dss::actions::forEachStep(action.steps, [&steps](const dss::actions::Step &, const QList<int> &) { ++steps; });
            QStringList triggers;
            for (const dss::actions::Trigger &t : action.triggers)
                triggers.append(t.type);
            rows.append({QString::number(++nr), action.name, action.group, yesNo(action.enabled),
                         triggers.isEmpty() ? QStringLiteral("—") : triggers.join(QStringLiteral(", ")),
                         QString::number(steps), action.id.toString(QUuid::WithoutBraces)});
        }
        printTable(rows);
        return kExitOk;
    }
    if (command == QLatin1String("aktion-setzen")) {
        QFile file(a.at(0));
        if (!file.open(QIODevice::ReadOnly))
            return fail(QStringLiteral("%1 nicht lesbar (%2)").arg(a.at(0), file.errorString()));
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
        if (!doc.isObject())
            return fail(QStringLiteral("%1 ist kein JSON-Objekt (%2)").arg(a.at(0), parseError.errorString()));
        dss::ChangeResult r;
        if (!changeOk(session.actionsRequest(QString::fromLatin1(dss::msg::kActionPut),
                                             {{QStringLiteral("action"), doc.object()}}, changeResult, &error), &r))
            return fail(error);
        out() << dss::savedStatusText(doc.object().value(QStringLiteral("name")).toString()) << '\n';
        return kExitOk;
    }
    if (command == QLatin1String("aktion-loeschen")) {
        const dss::actions::Action *action = findAction(a.at(0));
        if (!action)
            return fail(error);
        const QString name = action->name;
        dss::ChangeResult r;
        if (!changeOk(session.actionsRequest(QString::fromLatin1(dss::msg::kActionRemove),
                                             {{QStringLiteral("action_id"), action->id.toString(QUuid::WithoutBraces)}},
                                             changeResult, &error), &r))
            return fail(error);
        out() << "«" << name << "» gelöscht.\n";
        return kExitOk;
    }
    if (command == QLatin1String("aktion-test")) {
        const dss::actions::Action *action = findAction(a.at(0));
        if (!action)
            return fail(error);
        QJsonObject arguments;
        for (const QString &pair : a.mid(1)) {
            const qsizetype eq = pair.indexOf(QLatin1Char('='));
            if (eq <= 0) {
                err() << "Fehler: Argument «" << pair << "» hat nicht die Form ARG=WERT.\n\n" << usageText();
                return kExitUsage;
            }
            arguments.insert(pair.left(eq), pair.mid(eq + 1));
        }
        dss::ChangeResult r;
        if (!changeOk(session.actionsRequest(QString::fromLatin1(dss::msg::kActionTest),
                                             {{QStringLiteral("action_id"), action->id.toString(QUuid::WithoutBraces)},
                                              {QStringLiteral("arguments"), arguments},
                                              {QStringLiteral("dry_run"), !args.real}},
                                             changeResult, &error), &r))
            return fail(error);
        // Auf das Ende des Laufs warten (Abfrage alle 100 ms, höchstens bis zur Grenze von 15 min)
        const QDeadlineTimer deadline(dss::actions::kMaxRunDurationMs + 5000);
        dss::actions::RunRecord run;
        for (;;) {
            const std::optional<QJsonObject> reply = session.actionsRequest(
                QString::fromLatin1(dss::msg::kActionRunDetails), {{QStringLiteral("run_id"), r.id.toString(QUuid::WithoutBraces)}},
                QString::fromLatin1(dss::msg::kActionRun), &error);
            if (!reply)
                return fail(error);
            if (dss::messageType(*reply) == changeResult) {
                dss::ChangeResult missing;
                changeOk(reply, &missing);
                return fail(error);
            }
            if (!dss::parseActionRun(*reply, &run, &error))
                return fail(error);
            if (dss::actions::isFinished(run.state) || deadline.hasExpired())
                break;
            QThread::msleep(100);
        }
        out() << runLine(run) << '\n';
        for (const dss::actions::StepLogEntry &e : run.log) {
            QStringList path;
            for (int n : e.path)
                path.append(QString::number(n));
            out() << "  " << (path.isEmpty() ? QStringLiteral("–") : path.join(QLatin1Char('.'))) << ' '
                  << (e.type.isEmpty() ? QStringLiteral("Lauf") : e.type) << ": " << dss::actions::stepResultKey(e.result)
                  << (e.message.isEmpty() ? QString() : QStringLiteral(", ") + e.message) << '\n';
        }
        return run.state == dss::actions::RunState::Ok ? kExitOk : kExitError;
    }
    if (command == QLatin1String("laeufe")) {
        if (args.follow && !session.subscribeEvents({QStringLiteral("actions.")}, &error))
            return fail(error);
        const std::optional<QJsonObject> reply = session.actionsRequest(
            QString::fromLatin1(dss::msg::kGetActionRuns), {}, QString::fromLatin1(dss::msg::kActionRuns), &error);
        QList<dss::actions::RunRecord> runs;
        if (!reply || !dss::parseActionRuns(*reply, &runs, &error))
            return fail(error);
        for (const dss::actions::RunRecord &r : runs)
            out() << runLine(r) << '\n';
        out().flush();
        if (!args.follow)
            return kExitOk;
        for (;;) {
            const std::optional<QJsonObject> message = session.nextEventMessage(&error);
            if (!message)
                return fail(error);
            dss::events::Event event;
            if (dss::messageType(*message) != QLatin1String(dss::msg::kEvent)
                || !dss::parseEventMessage(*message, &event, &error)
                || event.type == QLatin1String("actions.run_changed"))
                continue;
            dss::actions::RunRecord r;
            QJsonObject data = event.data;
            if (event.type == QLatin1String("actions.run_started"))
                data.insert(QStringLiteral("queued_at"), event.time.toString(Qt::ISODateWithMs));
            else
                data.insert(QStringLiteral("finished_at"), event.time.toString(Qt::ISODateWithMs));
            if (!dss::runFromJson(data, &r, &error))
                continue;
            if (!r.startedAt.isValid())
                r.startedAt = event.time;
            out() << runLine(r) << '\n';
            out().flush();
        }
    }
    if (command == QLatin1String("warteschlange")) {
        static const QHash<QString, QString> controls{{QStringLiteral("anhalten"), QStringLiteral("pause")},
                                                      {QStringLiteral("fortsetzen"), QStringLiteral("resume")},
                                                      {QStringLiteral("leeren"), QStringLiteral("clear")}};
        if (!controls.contains(a.at(1))) {
            err() << "Fehler: «" << a.at(1) << "»: anhalten, fortsetzen oder leeren.\n\n" << usageText();
            return kExitUsage;
        }
        QJsonValue queueId = QJsonValue::Null;
        if (a.at(0) != QLatin1String("Standard")) {
            const auto q = std::find_if(config.queues.cbegin(), config.queues.cend(),
                                        [&](const dss::actions::Queue &queue) { return queue.name == a.at(0); });
            if (q == config.queues.cend())
                return fail(QStringLiteral("Keine Warteschlange «%1»").arg(a.at(0)));
            queueId = q->id.toString(QUuid::WithoutBraces);
        }
        dss::ChangeResult r;
        if (!changeOk(session.actionsRequest(QString::fromLatin1(dss::msg::kQueueControl),
                                             {{QStringLiteral("queue_id"), queueId}, {QStringLiteral("control"), controls.value(a.at(1))}},
                                             changeResult, &error), &r))
            return fail(error);
        out() << "Warteschlange «" << a.at(0) << "»: " << a.at(1) << ".\n";
        return kExitOk;
    }
    if (command == QLatin1String("zuschauer-import")) {
        // Der Kern liest den Export und schreibt (K-03); der Pfad gilt für ihn, darum absolut
        const QString exportDir = QFileInfo(a.at(0)).absoluteFilePath();
        const std::optional<QJsonObject> reply = session.actionsRequest(
            QString::fromLatin1(dss::msg::kViewerImport),
            {{QStringLiteral("path"), exportDir}, {QStringLiteral("dry_run"), !args.importFinal},
             {QStringLiteral("overwrite"), args.importOverwrite}},
            QString::fromLatin1(dss::msg::kViewerImportResult), &error);
        if (!reply)
            return fail(error);
        dss::ChangeResult r;
        if (dss::messageType(*reply) == QLatin1String(dss::msg::kChangeResult)) {
            changeOk(reply, &r);
            return fail(error);
        }
        dss::ViewerImportResult imported;
        if (!dss::parseViewerImportResult(*reply, &imported, &error))
            return fail(error);
        out() << "Export: " << exportDir << '\n' << imported.report;
        if (!imported.report.endsWith(QLatin1Char('\n')))
            out() << '\n';
        if (!imported.dryRun) {
            if (imported.written.isEmpty())
                out() << "Nichts geändert, nichts geschrieben.\n";
            else
                out() << "Geschrieben: " << imported.written.join(QStringLiteral(", ")) << "\nSicherung: "
                      << imported.backup << '\n';
        }
        return kExitOk;
    }
    // variablen
    const std::optional<QJsonObject> reply = session.actionsRequest(
        QString::fromLatin1(dss::msg::kGetVariables), {}, QString::fromLatin1(dss::msg::kVariables), &error);
    dss::VariablesInfo vars;
    if (!reply || !dss::parseVariablesMessage(*reply, &vars, &error))
        return fail(error);
    if (!vars.fileError.isEmpty())
        err() << "Fehler in der Datei: " << vars.fileError << '\n';
    if (args.count) {
        // Nur Anzahlen je Name (zum Beispiel nach dem Import), ohne Werte und ohne Zuschauer
        QMap<QString, std::pair<int, int>> counts; // Name → (für alle, je Zuschauer)
        for (auto it = vars.persisted.global.cbegin(); it != vars.persisted.global.cend(); ++it)
            ++counts[it.key()].first;
        for (const dss::actions::VariableMap &user : std::as_const(vars.persisted.users)) {
            for (auto it = user.cbegin(); it != user.cend(); ++it)
                ++counts[it.key()].second;
        }
        QList<QStringList> rows{{QStringLiteral("Name"), QStringLiteral("Für alle"), QStringLiteral("Zuschauer")}};
        for (auto it = counts.cbegin(); it != counts.cend(); ++it)
            rows.append({it.key(), QString::number(it->first), QString::number(it->second)});
        printTable(rows);
        out() << vars.persisted.users.size() << " Zuschauer mit dauerhaften Variablen\n";
        return kExitOk;
    }
    QList<QStringList> rows{{QStringLiteral("Für"), QStringLiteral("Name"), QStringLiteral("Wert"), QStringLiteral("Art"),
                             QStringLiteral("Herkunft")}};
    for (auto it = vars.persisted.global.cbegin(); it != vars.persisted.global.cend(); ++it)
        rows.append({QStringLiteral("alle"), it.key(), dss::variableValueText(it->value), QStringLiteral("dauerhaft"),
                     dss::actions::variableOriginKey(it->origin)});
    for (auto it = vars.volatileGlobal.cbegin(); it != vars.volatileGlobal.cend(); ++it)
        rows.append({QStringLiteral("alle"), it.key(), dss::variableValueText(*it), QStringLiteral("flüchtig"), QStringLiteral("—")});
    for (auto u = vars.persisted.users.cbegin(); u != vars.persisted.users.cend(); ++u) {
        for (auto it = u->cbegin(); it != u->cend(); ++it)
            rows.append({u.key(), it.key(), dss::variableValueText(it->value), QStringLiteral("dauerhaft"),
                         dss::actions::variableOriginKey(it->origin)});
    }
    for (auto u = vars.volatileUsers.cbegin(); u != vars.volatileUsers.cend(); ++u) {
        for (auto it = u->cbegin(); it != u->cend(); ++it)
            rows.append({u.key(), it.key(), dss::variableValueText(*it), QStringLiteral("flüchtig"), QStringLiteral("—")});
    }
    printTable(rows);
    return kExitOk;
}

} // namespace

// --- Kamera-Dienst (P15 d2) ---

int runCamera(const Arguments &args)
{
    const QString command = args.positional.first();
    const QStringList a = args.positional.mid(1);
    const auto usageError = [](const QString &message) {
        err() << "Fehler: " << message << "\n\n" << usageText();
        return kExitUsage;
    };
    const auto fail = [](const QString &message) {
        err() << "Fehler: " << message << '\n';
        return kExitError;
    };
    const bool status = command == QLatin1String("kamera-status");
    const bool generic = command == QLatin1String("kamera-aufruf");
    if ((status && !a.isEmpty()) || (generic && (a.size() < 2 || a.size() > 3)) || (!status && !generic && a.size() != 1))
        return usageError(QStringLiteral("%1: falsche Anzahl Argumente (%2).").arg(command).arg(a.size()));

    // Anfrage zusammenstellen und mit derselben festen Liste prüfen wie der Kern
    dss::CameraCall call;
    if (command == QLatin1String("kamera-preset")) {
        call.method = QStringLiteral("POST");
        call.path = QStringLiteral("camera-presets/%1/recall").arg(a.at(0));
    } else if (command == QLatin1String("licht-preset")) {
        call.method = QStringLiteral("POST");
        call.path = QStringLiteral("light-presets/%1/recall").arg(a.at(0));
    } else if (generic) {
        call.method = a.at(0).toUpper();
        call.path = dss::cameraApiPath(a.at(1));
        if (a.size() == 3) {
            QJsonParseError parseError;
            const QJsonDocument doc = QJsonDocument::fromJson(a.at(2).toUtf8(), &parseError);
            if (parseError.error != QJsonParseError::NoError || !doc.isObject())
                return usageError(QStringLiteral("JSON «%1» ist kein Objekt.").arg(a.at(2)));
            call.body = doc.object();
        }
    }
    if (!status) {
        if (const QString problem = dss::checkCameraCall(call.method, call.path); !problem.isEmpty())
            return usageError(problem);
    }

    const QString socketPath = args.connection.isEmpty() ? dss::defaultConnectionPath() : args.connection;
    dss::CoreSession session(kCameraTimeoutMs);
    QString error;
    bool notRunning = false;
    if (!session.open(socketPath, QStringLiteral("dss-cli"), &error, &notRunning)) {
        err() << "Fehler: " << error << ".\n";
        if (!notRunning)
            return kExitError;
        err() << "Den Kamera-Dienst erreicht dss-cli über den Kern. Kern starten:  systemctl --user start "
              << dss::coreUnitName() << '\n';
        return kExitCoreNotRunning;
    }

    if (status) {
        // Nach hello schickt der Kern camera_service
        const std::optional<QJsonObject> message = session.waitForMessage(QString::fromLatin1(dss::msg::kCameraService), &error);
        dss::CameraServiceInfo info;
        if (!message || !dss::parseCameraService(*message, &info, &error))
            return fail(error);
        out() << "Zustand: " << info.state << '\n';
        if (!info.message.isEmpty())
            out() << "Meldung: " << info.message << '\n';
        if (!info.status.isEmpty())
            out() << QJsonDocument(info.status).toJson(QJsonDocument::Indented);
        return kExitOk;
    }

    QJsonObject fields{{QStringLiteral("method"), call.method}, {QStringLiteral("path"), call.path}};
    if (call.body)
        fields.insert(QStringLiteral("body"), *call.body);
    const std::optional<QJsonObject> reply = session.actionsRequest(QString::fromLatin1(dss::msg::kCameraCall), fields,
                                                                    QString::fromLatin1(dss::msg::kCameraResult), &error);
    dss::CameraResult result;
    if (!reply || !dss::parseCameraResult(*reply, &result, &error))
        return fail(error);
    if (result.status == 0)
        return fail(result.error);
    out() << QJsonDocument(result.body).toJson(QJsonDocument::Indented);
    if (result.status < 200 || result.status >= 300) {
        err() << "Fehler: Kamera-Dienst antwortet " << result.status << ": "
              << result.body.value(QStringLiteral("message")).toString() << '\n';
        return kExitError;
    }
    return kExitOk;
}

// --- Probelauf Chat (P16 A9, Plan P16 4.6) ---

namespace demo {

// Erfundene Zuschauer, nur für den Probelauf (Twitch-ID, YouTube-Kanal-ID, Name, Twitch-Farbe;
// leere Farbe = Standardfarbe des Kerns)
struct Viewer
{
    const char *twitchId;
    const char *youtubeId;
    const char *name;
    const char *color;
};
constexpr Viewer kViewers[] = {
    {"900000101", "UCdssprobelauf000000001", "Bergkristall", "#1E90FF"},
    {"900000102", "UCdssprobelauf000000002", "Nachteule_42", ""},
    {"900000103", "UCdssprobelauf000000003", "PixelPilotin", "#FF69B4"},
    {"900000104", "UCdssprobelauf000000004", "Zugvogel", "#000080"},
    {"900000105", "UCdssprobelauf000000005", "Glitzerkatze", "#9ACD32"},
    {"900000106", "UCdssprobelauf000000006", "Timeout_Tobi", "#FF4500"},
};

enum class Kind { Plain, TwitchEmote, EmoteWords, Gif, ToDelete, ToTimeout };

// Eine Nachricht der Vorlage. EmoteWords: {0}, {1} … sind Namen der Emotes, die der Kern nennt.
// TwitchEmote: Text, dann twitchEmotes Mal Kappa als Fragment (nur Twitch).
struct Line
{
    Kind kind;
    int viewer;
    const char *text;
    int twitchEmotes = 0;
};
constexpr Line kLines[] = {
    {Kind::TwitchEmote, 0, "Hallo zusammen", 1},
    {Kind::EmoteWords, 1, "Das Overlay sieht richtig gut aus {0} {1}"},
    {Kind::Plain, 2, "Ein etwas längerer Text, damit man den Zeilenumbruch sieht: Grüezi mitenand, heute gibt "
                     "es Überraschungen, Äpfel, Öl und viel Luft zwischen den Zeilen. Danke für den Stream!"},
    {Kind::ToDelete, 3, "Diese Nachricht wird gleich gelöscht."},
    {Kind::Gif, 4, "Schaut euch das an"},
    {Kind::EmoteWords, 0, "{2} {3} {0}"},
    {Kind::ToTimeout, 5, "Ich bekomme gleich einen Timeout, dann verschwinden meine Nachrichten."},
    {Kind::Plain, 1, "Welche Schrift ist das? Be Vietnam Pro?"},
    {Kind::TwitchEmote, 2, "Zweimal:", 2},
    {Kind::EmoteWords, 3, "Animiert: {0} und {4}"},
    {Kind::Plain, 5, "Noch eine Nachricht vor dem Timeout."},
    {Kind::Plain, 4, "Bis später, schönen Abend!"},
};

// Kappa (Twitch, global, statisch), wie in den Tests (tests/tst_kernchat.cpp)
constexpr char kTwitchEmoteId[] = "25";
constexpr char kTwitchEmoteName[] = "Kappa";
// P16 N1: echtes GIF bei Giphy, das Beispiel aus der Doku von Twitch (gifs-Tag, «Y A Y Yes GIF by
// Djemilah Birnie», https://dev.twitch.tv/docs/chat/irc/; Recherche
// docs/archiv/recherchen/2026-11-16-twitch-gif.md); die erfundene Kennung «dss-probelauf» beantwortet
// Giphy mit 403. Adresse wie von Twitch ohne Query. Ohne Netz liefert es der Emote-Testserver
// (scripts/vorfuehrung-stub.py, jeder Pfad unter *.giphy.com). Lädt es nicht, bekommt es keine Zeile.
constexpr char kGifId[] = "joSNxeswxuc74Juo8X";
constexpr char kGifUrl[] = "https://media4.giphy.com/media/joSNxeswxuc74Juo8X/giphy.gif";

QJsonObject event(const QString &type, const QString &origin, const QString &originId, const QJsonObject &data)
{
    return {{QStringLiteral("id"), QUuid::createUuid().toString(QUuid::WithoutBraces)},
            {QStringLiteral("type"), type},
            {QStringLiteral("origin"), origin},
            {QStringLiteral("time"), QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
            {QStringLiteral("origin_id"), originId},
            {QStringLiteral("data"), data}};
}

// Fragment wie aus EventSub (docs/08, «Ereignisfluss»)
QJsonObject fragment(const QString &type, const QString &text, const QString &emoteId = {}, const QString &gifUrl = {})
{
    const auto orNull = [](const QJsonValue &v, bool set) { return set ? v : QJsonValue(QJsonValue::Null); };
    return {{QStringLiteral("type"), type},
            {QStringLiteral("text"), text},
            {QStringLiteral("emote_id"), orNull(emoteId, !emoteId.isEmpty())},
            {QStringLiteral("emote_format"), orNull(QJsonArray{QStringLiteral("static")}, !emoteId.isEmpty())},
            {QStringLiteral("gif_id"), orNull(QString::fromLatin1(kGifId), !gifUrl.isEmpty())},
            {QStringLiteral("gif_url"), orNull(gifUrl, !gifUrl.isEmpty())}};
}

// twitch.chat_message mit allen Feldern der Typenliste (eventtypes.h)
QJsonObject twitchMessage(const QString &messageId, const Viewer &v, const QString &text, const QJsonArray &fragments)
{
    const QString name = QString::fromUtf8(v.name);
    const QString color = QString::fromLatin1(v.color);
    const QJsonObject data{{QStringLiteral("message_id"), messageId},
                           {QStringLiteral("user_id"), QString::fromLatin1(v.twitchId)},
                           {QStringLiteral("user_login"), name.toLower()},
                           {QStringLiteral("user_name"), name},
                           {QStringLiteral("text"), text},
                           {QStringLiteral("fragments"), fragments},
                           {QStringLiteral("color"), color},
                           {QStringLiteral("badges"), QJsonArray()},
                           {QStringLiteral("role"), 1},
                           {QStringLiteral("is_subscriber"), false},
                           {QStringLiteral("is_vip"), false},
                           {QStringLiteral("is_moderator"), false},
                           {QStringLiteral("is_broadcaster"), false},
                           {QStringLiteral("is_bot_account"), false},
                           {QStringLiteral("bits"), 0},
                           {QStringLiteral("reply_to"), QJsonValue::Null},
                           {QStringLiteral("reward_id"), QJsonValue::Null},
                           {QStringLiteral("message_type"), QStringLiteral("text")},
                           {QStringLiteral("is_highlight"), false},
                           {QStringLiteral("source_broadcaster_id"), QJsonValue::Null}};
    return event(QStringLiteral("twitch.chat_message"), QStringLiteral("twitch"), messageId, data);
}

// youtube.chat_message mit allen Feldern der Typenliste (eventtypes.h). YouTube kennt keine
// Fragmente und keine GIFs; Unicode-Emoji bleiben Text (Plan P16, 6.)
QJsonObject youtubeMessage(const QString &messageId, const Viewer &v, const QString &text)
{
    const QJsonObject data{{QStringLiteral("message_id"), messageId},
                           {QStringLiteral("user_id"), QString::fromLatin1(v.youtubeId)},
                           {QStringLiteral("user_name"), QString::fromUtf8(v.name)},
                           {QStringLiteral("text"), text},
                           {QStringLiteral("is_owner"), false},
                           {QStringLiteral("is_moderator"), false},
                           {QStringLiteral("is_member"), false},
                           {QStringLiteral("is_verified"), false},
                           {QStringLiteral("super_chat"), QJsonValue::Null}};
    return event(QStringLiteral("youtube.chat_message"), QStringLiteral("youtube"), messageId, data);
}

// {k} → Name k (zyklisch); ohne Namen nullopt
std::optional<QString> withEmotes(const QString &text, const QStringList &names)
{
    if (names.isEmpty())
        return std::nullopt;
    QString result = text;
    static const QRegularExpression placeholder(QStringLiteral("\\{(\\d+)\\}"));
    QRegularExpressionMatch m;
    while ((m = placeholder.match(result)).hasMatch())
        result.replace(m.capturedStart(), m.capturedLength(), names.at(m.captured(1).toInt() % names.size()));
    return result;
}

} // namespace demo

int runDemoChat(const Arguments &args)
{
    if (args.positional.size() != 1) {
        err() << "Fehler: probelauf-chat erwartet keine Argumente.\n\n" << usageText();
        return kExitUsage;
    }
    const QString platform = args.demoPlatform.value_or(QStringLiteral("twitch"));
    if (platform != QLatin1String("twitch") && platform != QLatin1String("youtube") && platform != QLatin1String("beide")) {
        err() << "Fehler: --plattform braucht twitch, youtube oder beide.\n\n" << usageText();
        return kExitUsage;
    }
    int count = 12;
    int intervalMs = 1500;
    QString error;
    if ((args.demoCount && !parseInt(*args.demoCount, QStringLiteral("--anzahl"), &count, &error))
        || (args.demoIntervalMs && !parseInt(*args.demoIntervalMs, QStringLiteral("--abstand"), &intervalMs, &error))) {
        err() << "Fehler: " << error << "\n\n" << usageText();
        return kExitUsage;
    }
    if (count < 1 || count > 500 || intervalMs < 0 || intervalMs > 60000) {
        err() << "Fehler: --anzahl 1 bis 500, --abstand 0 bis 60000.\n\n" << usageText();
        return kExitUsage;
    }

    const QString socketPath = args.connection.isEmpty() ? dss::defaultConnectionPath() : args.connection;
    dss::CoreSession session;
    bool notRunning = false;
    if (!session.open(socketPath, QStringLiteral("dss-cli"), &error, &notRunning)) {
        err() << "Fehler: " << error << ".\n";
        if (!notRunning)
            return kExitError;
        err() << "Der Probelauf braucht einen laufenden Kern mit --vorfuehrung.\n";
        return kExitCoreNotRunning;
    }

    // demo_event schicken; false mit Meldung, code = Fehlercode des Kerns (leer: keine Antwort)
    const auto send = [&](const QJsonObject &event, QString *code) {
        code->clear();
        const std::optional<QJsonObject> reply = session.actionsRequest(
            QString::fromLatin1(dss::msg::kDemoEvent), {{QStringLiteral("event"), event}},
            QString::fromLatin1(dss::msg::kChangeResult), &error);
        dss::ChangeResult r;
        if (!reply || !dss::parseChangeResult(*reply, &r, &error))
            return false;
        if (!r.ok) {
            *code = r.code;
            error = r.message;
        }
        return r.ok;
    };
    // Namen der Emotes: der Kern lädt die Listen erst mit einer Chat-Quelle, darum kurz warten
    std::optional<QStringList> names;
    const auto emoteNames = [&]() -> QStringList {
        if (names)
            return *names;
        const QDeadlineTimer deadline(3000);
        QStringList found;
        do {
            const std::optional<QJsonObject> reply = session.actionsRequest(
                QString::fromLatin1(dss::msg::kGetDemoEmotes), {}, QString::fromLatin1(dss::msg::kDemoEmotes), &error);
            if (!reply || !dss::parseDemoEmotesMessage(*reply, &found, &error))
                found.clear();
            if (!found.isEmpty())
                break;
            QThread::msleep(200);
        } while (!deadline.hasExpired());
        if (found.isEmpty())
            err() << "Hinweis: Der Kern nennt keine Emotes von BTTV, 7TV oder FFZ (keine Chat-Quelle, oder die "
                     "Listen sind nicht geladen); diese Nachrichten kommen als Text.\n";
        names = found;
        return found;
    };

    struct Sent
    {
        bool youtube;
        QString messageId;
        const demo::Viewer *viewer;
    };
    std::optional<Sent> toDelete;
    std::optional<Sent> toTimeout;
    int sent = 0;
    const QString run = QUuid::createUuid().toString(QUuid::Id128).left(8);
    const auto pause = [&] {
        out().flush();
        if (intervalMs > 0)
            QThread::msleep(ulong(intervalMs));
    };

    for (int i = 0; i < count; ++i) {
        const demo::Line &line = demo::kLines[i % std::size(demo::kLines)];
        const demo::Viewer &viewer = demo::kViewers[line.viewer];
        const bool youtube = platform == QLatin1String("youtube") || (platform == QLatin1String("beide") && i % 2 == 1);
        if (i > 0)
            pause();
        const QString messageId = QStringLiteral("probelauf-%1-%2").arg(run).arg(i + 1);
        QString text = QString::fromUtf8(line.text);
        QJsonArray fragments;
        if (line.kind == demo::Kind::EmoteWords) {
            text = demo::withEmotes(text, emoteNames()).value_or(QStringLiteral("Hier stünden Emotes von BTTV, 7TV und FFZ."));
        } else if (line.kind == demo::Kind::TwitchEmote && !youtube) {
            const int times = line.twitchEmotes;
            fragments.append(demo::fragment(QStringLiteral("text"), text + QLatin1Char(' ')));
            for (int k = 0; k < times; ++k) {
                if (k > 0)
                    fragments.append(demo::fragment(QStringLiteral("text"), QStringLiteral(" ")));
                fragments.append(demo::fragment(QStringLiteral("emote"), QString::fromLatin1(demo::kTwitchEmoteName),
                                                QString::fromLatin1(demo::kTwitchEmoteId)));
            }
            text += QStringLiteral(" Kappa").repeated(times);
        } else if (line.kind == demo::Kind::TwitchEmote) {
            // YouTube: Unicode-Emoji statt Twitch-Emote (winkende Hand U+1F44B)
            text += QStringLiteral(" \U0001F44B").repeated(line.twitchEmotes);
        } else if (line.kind == demo::Kind::Gif && !youtube) {
            fragments.append(demo::fragment(QStringLiteral("text"), text + QLatin1Char(' ')));
            fragments.append(demo::fragment(QStringLiteral("gif"), QString::fromLatin1(demo::kGifId), {},
                                            QString::fromLatin1(demo::kGifUrl)));
            text += QLatin1Char(' ') + QString::fromLatin1(demo::kGifId);
        }
        if (fragments.isEmpty())
            fragments.append(demo::fragment(QStringLiteral("text"), text));

        QString code;
        const QJsonObject event = youtube ? demo::youtubeMessage(messageId, viewer, text)
                                          : demo::twitchMessage(messageId, viewer, text, fragments);
        if (!send(event, &code)) {
            if (code == QLatin1String(dss::err::kUnknownType)) {
                err() << "Fehler: " << error << ". Kern mit --vorfuehrung starten.\n";
                return kExitError;
            }
            err()<< "Fehler: " << error << '\n';
            return kExitError;
        }
        ++sent;
        out() << QStringLiteral("Nachricht %1 von %2 (%3, %4)")
                     .arg(i + 1)
                     .arg(count)
                     .arg(youtube ? QStringLiteral("YouTube") : QStringLiteral("Twitch"), QString::fromUtf8(viewer.name))
              << '\n';
        if (line.kind == demo::Kind::ToDelete && !toDelete)
            toDelete = Sent{youtube, messageId, &viewer};
        if (line.kind == demo::Kind::ToTimeout && !toTimeout)
            toTimeout = Sent{youtube, messageId, &viewer};
    }
    if (sent == 0) {
        err() << "Fehler: keine Nachricht gesendet.\n";
        return kExitError;
    }

    // Moderation am Ende: eine Nachricht gelöscht, ein Zuschauer im Timeout (Plan 4.6)
    QString code;
    if (toDelete) {
        pause();
        const QJsonObject e = toDelete->youtube
            ? demo::event(QStringLiteral("youtube.message_deleted"), QStringLiteral("youtube"), QString(),
                          {{QStringLiteral("message_id"), toDelete->messageId}})
            : demo::event(QStringLiteral("twitch.chat_message_deleted"), QStringLiteral("twitch"), QString(),
                          {{QStringLiteral("message_id"), toDelete->messageId},
                           {QStringLiteral("user_id"), QString::fromLatin1(toDelete->viewer->twitchId)}});
        if (!send(e, &code)) {
            err() << "Fehler: " << error << '\n';
            return kExitError;
        }
        out() << "Nachricht von " << QString::fromUtf8(toDelete->viewer->name) << " gelöscht.\n";
    }
    if (toTimeout) {
        pause();
        const QJsonObject e = toTimeout->youtube
            ? demo::event(QStringLiteral("youtube.user_banned"), QStringLiteral("youtube"), QString(),
                          {{QStringLiteral("user_id"), QString::fromLatin1(toTimeout->viewer->youtubeId)},
                           {QStringLiteral("ban_type"), QStringLiteral("temporary")},
                           {QStringLiteral("duration_s"), 300}})
            : demo::event(QStringLiteral("twitch.chat_user_cleared"), QStringLiteral("twitch"), QString(),
                          {{QStringLiteral("user_id"), QString::fromLatin1(toTimeout->viewer->twitchId)}});
        if (!send(e, &code)) {
            err() << "Fehler: " << error << '\n';
            return kExitError;
        }
        out() << "Timeout für " << QString::fromUtf8(toTimeout->viewer->name) << ".\n";
    }
    out() << "Probelauf fertig: " << sent << " Nachrichten.\n";
    return kExitOk;
}

// --- YouTube (P16 A12) ---

// youtube-status: Konto, Live-Chat und Kontingent aus youtube_status (nach hello). Die Adresse der
// Zustimmung (mit state) gibt dss-cli nicht aus.
int runYouTubeStatus(const Arguments &args)
{
    if (args.positional.size() != 1) {
        err() << "Fehler: youtube-status erwartet keine Argumente.\n\n" << usageText();
        return kExitUsage;
    }
    const QString socketPath = args.connection.isEmpty() ? dss::defaultConnectionPath() : args.connection;
    dss::CoreSession session;
    QString error;
    bool notRunning = false;
    if (!session.open(socketPath, QStringLiteral("dss-cli"), &error, &notRunning)) {
        err() << "Fehler: " << error << ".\n";
        if (!notRunning)
            return kExitError;
        err() << "Kern starten:  systemctl --user start " << dss::coreUnitName() << '\n';
        return kExitCoreNotRunning;
    }
    const std::optional<QJsonObject> message = session.waitForMessage(QString::fromLatin1(dss::msg::kYouTubeStatus), &error);
    dss::YouTubeStatusInfo info;
    if (!message || !dss::parseYouTubeStatus(*message, &info, &error)) {
        err() << "Fehler: " << error << '\n';
        return kExitError;
    }
    if (!info.enabled) {
        out() << "YouTube: " << info.accountMessage << '\n';
        return kExitOk;
    }
    out() << "Konto: " << info.accountState;
    if (!info.channelTitle.isEmpty())
        out() << " (" << info.channelTitle << ", " << info.channelId << ')';
    out() << '\n';
    if (!info.accountMessage.isEmpty())
        out() << "Meldung: " << info.accountMessage << '\n';
    if (info.loginPending)
        out() << "Anmeldung im Browser läuft bis " << info.loginPending->expiresAt.toLocalTime().toString(Qt::ISODate)
              << '\n';
    out() << "Live-Chat: " << info.chatState;
    if (!info.broadcastTitle.isEmpty())
        out() << " («" << info.broadcastTitle << "»)";
    out() << '\n';
    if (!info.chatMessage.isEmpty())
        out() << "Meldung: " << info.chatMessage << '\n';
    out() << "Kontingent heute: " << info.quotaUsed << " von " << info.quotaLimit << " Einheiten (Halt bei "
          << info.quotaStopAt << (info.quotaStopped ? ", angehalten" : "") << ")\n";
    if (info.quotaResetAt.isValid())
        out() << "Tageswechsel bei Google: " << info.quotaResetAt.toLocalTime().toString(Qt::ISODate) << '\n';
    return kExitOk;
}

// P16 B6: farbwahl (Stand aus color_vote nach hello) und farbwahl-zuruecksetzen (color_vote_reset)
int runColorVote(const Arguments &args)
{
    const QString command = args.positional.first();
    if (args.positional.size() != 1) {
        err() << "Fehler: " << command << ": keine Argumente erwartet.\n\n" << usageText();
        return kExitUsage;
    }
    const QString socketPath = args.connection.isEmpty() ? dss::defaultConnectionPath() : args.connection;
    dss::CoreSession session;
    QString error;
    bool notRunning = false;
    if (!session.open(socketPath, QStringLiteral("dss-cli"), &error, &notRunning)) {
        err() << "Fehler: " << error << ".\n";
        if (!notRunning)
            return kExitError;
        err() << "Kern starten:  systemctl --user start " << dss::coreUnitName() << '\n';
        return kExitCoreNotRunning;
    }
    if (command == QLatin1String("farbwahl-zuruecksetzen")) {
        const std::optional<dss::ChangeResult> r =
            session.request(dss::colorVoteRequestMessage(dss::msg::kColorVoteReset, 0), &error);
        if (!r || !r->ok) {
            err() << "Fehler: " << (r ? r->message : error) << '\n';
            return kExitError;
        }
        out() << "Farbwahl zurückgesetzt.\n";
        return kExitOk;
    }
    const std::optional<QJsonObject> message = session.waitForMessage(QString::fromLatin1(dss::msg::kColorVote), &error);
    dss::ColorVoteInfo info;
    if (!message || !dss::parseColorVoteMessage(*message, &info, &error)) {
        err() << "Fehler: " << error << '\n';
        return kExitError;
    }
    out() << "Ziel: " << (info.hue ? QStringLiteral("%1 Grad").arg(*info.hue, 0, 'f', 1) : QStringLiteral("keines"))
          << '\n';
    out() << "Kosten: " << info.cost << " Kanalpunkte, Halbwertszeit: " << info.halfLifeMinutes << " min\n";
    // P17 B1: Modus und Runde (im Durchlauf mit dem Farbton beim Senden)
    out() << "Modus: " << dss::reglerModeIniKey(info.mode) << ", Runde: " << info.cycleMs / 60000 << " min";
    if (info.mode == dss::ReglerMode::Auto && info.anchorHue)
        out() << ", Farbton jetzt "
              << QString::number(dss::reglerHue(*info.anchorHue, info.anchorElapsedMs, info.cycleMs), 'f', 1) << " Grad";
    if (info.mode == dss::ReglerMode::Fixed && info.fixedHue) // P17b-1
        out() << ", Farbton " << QString::number(*info.fixedHue, 'f', 1) << " Grad";
    out() << '\n';
    for (dss::VoteColor color : dss::kVoteColors) {
        const QString key = dss::voteColorKey(color);
        const dss::ColorRewardInfo reward = info.rewards.value(key);
        out() << dss::voteColorName(color) << ": " << info.points.value(key) << " Punkte, Belohnung " << reward.state;
        if (!reward.message.isEmpty())
            out() << " (" << reward.message << ')';
        out() << '\n';
    }
    if (!info.fileError.isEmpty())
        out() << "farbwahl.json ungültig: " << info.fileError << '\n';
    return kExitOk;
}

// P17 B1 (Plan P17 3.1): farbwahl-modus kanalpunkte|automatisch|fest [--runde MIN] [--farbton GRAD]
// über update_settings (fest und --farbton seit P17b-1)
int runColorMode(const Arguments &args)
{
    const QStringList &a = args.positional;
    const std::optional<dss::ReglerMode> mode = a.size() == 2 ? dss::reglerModeFromIniKey(a.at(1)) : std::nullopt;
    if (!mode) {
        err() << "Fehler: farbwahl-modus braucht kanalpunkte, automatisch oder fest.\n\n" << usageText();
        return kExitUsage;
    }
    dss::SettingsUpdate update;
    update.colorMode = *mode;
    if (args.colorFixedHue) {
        if (*mode != dss::ReglerMode::Fixed) {
            err() << "Fehler: --farbton gilt nur mit fest.\n\n" << usageText();
            return kExitUsage;
        }
        bool number = false;
        const double hue = QString(*args.colorFixedHue).replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&number);
        if (!number) {
            err() << "Fehler: --farbton «" << *args.colorFixedHue << "» ist keine Zahl.\n\n" << usageText();
            return kExitUsage;
        }
        if (const QString e = dss::validateReglerFixedHue(hue); !e.isEmpty()) {
            err() << "Fehler: " << e << '\n';
            return kExitUsage;
        }
        update.colorFixedHue = hue;
    }
    if (args.colorCycle) {
        int minutes = 0;
        QString parseError;
        if (!parseInt(*args.colorCycle, QStringLiteral("--runde"), &minutes, &parseError)) {
            err() << "Fehler: " << parseError << "\n\n" << usageText();
            return kExitUsage;
        }
        if (const QString e = dss::validateColorCycle(minutes); !e.isEmpty()) {
            err() << "Fehler: " << e << '\n';
            return kExitUsage;
        }
        update.colorCycleMinutes = minutes;
    }
    const QString socketPath = args.connection.isEmpty() ? dss::defaultConnectionPath() : args.connection;
    dss::CoreSession session;
    QString error;
    bool notRunning = false;
    if (!session.open(socketPath, QStringLiteral("dss-cli"), &error, &notRunning)) {
        err() << "Fehler: " << error << ".\n";
        if (!notRunning)
            return kExitError;
        err() << "Kern starten:  systemctl --user start " << dss::coreUnitName() << '\n';
        return kExitCoreNotRunning;
    }
    const std::optional<dss::ChangeResult> result = session.updateSettings(update, &error);
    if (!result || !result->ok) {
        err() << "Fehler: " << (result ? result->message : error) << '\n';
        return kExitError;
    }
    const std::optional<dss::SettingsInfo> info = session.getSettings(&error);
    if (!info) {
        err() << "Fehler: " << error << '\n';
        return kExitError;
    }
    out() << "Modus: " << dss::reglerModeIniKey(info->settings.colorMode) << ", Runde: "
          << info->settings.colorCycleMinutes << " min, Farbton: "
          << QString::number(info->settings.colorFixedHue, 'f', 1) << " Grad\n";
    return kExitOk;
}

// P16 B9 (Plan 5.5): probelauf-farbe legt nachgestellte twitch.reward_redeemed mit der Marke demo auf den
// Fluss, mit den festen Kennungen aus demoRewardId, über demo_event aus P16 A9 (nur mit dss-core
// --vorfuehrung).
int runColorDemo(const Arguments &args)
{
    const QStringList &a = args.positional;
    if (a.size() < 2 || a.size() > 3) {
        err() << "Fehler: probelauf-farbe braucht FARBE und höchstens PUNKTE.\n\n" << usageText();
        return kExitUsage;
    }
    std::optional<dss::VoteColor> color;
    for (dss::VoteColor c : dss::kVoteColors) {
        const QString name = dss::voteColorName(c).toLower();
        QString ascii = name;
        ascii.replace(QStringLiteral("ü"), QStringLiteral("ue"));
        if (a.at(1).toLower() == name || a.at(1).toLower() == ascii)
            color = c;
    }
    if (!color) {
        err() << "Fehler: Farbe «" << a.at(1) << "» unbekannt (rot, orange, gruen, tuerkis, blau, violett).\n";
        return kExitUsage;
    }
    std::optional<int> points;
    if (a.size() == 3) {
        bool ok = false;
        points = a.at(2).toInt(&ok);
        if (!ok || *points < 1 || *points > dss::kColorVoteMaxCost) {
            err() << "Fehler: PUNKTE «" << a.at(2) << "»: erlaubt sind 1 bis " << dss::kColorVoteMaxCost << ".\n";
            return kExitUsage;
        }
    }
    int count = 1;
    int intervalMs = 1000;
    QString parseError;
    if ((args.demoCount && !parseInt(*args.demoCount, QStringLiteral("--anzahl"), &count, &parseError))
        || (args.demoIntervalMs && !parseInt(*args.demoIntervalMs, QStringLiteral("--abstand"), &intervalMs, &parseError))) {
        err() << "Fehler: " << parseError << "\n\n" << usageText();
        return kExitUsage;
    }
    if (count < 1 || count > 100 || intervalMs < 0 || intervalMs > 60000) {
        err() << "Fehler: --anzahl 1 bis 100, --abstand 0 bis 60000 ms.\n";
        return kExitUsage;
    }
    const QString socketPath = args.connection.isEmpty() ? dss::defaultConnectionPath() : args.connection;
    dss::CoreSession session;
    QString error;
    bool notRunning = false;
    if (!session.open(socketPath, QStringLiteral("dss-cli"), &error, &notRunning)) {
        err() << "Fehler: " << error << ".\n";
        if (!notRunning)
            return kExitError;
        err() << "Kern starten:  systemctl --user start " << dss::coreUnitName() << '\n';
        return kExitCoreNotRunning;
    }
    if (!points) { // Kosten aus kern.ini (color_vote nach hello)
        const std::optional<QJsonObject> message = session.waitForMessage(QString::fromLatin1(dss::msg::kColorVote), &error);
        dss::ColorVoteInfo info;
        if (!message || !dss::parseColorVoteMessage(*message, &info, &error)) {
            err() << "Fehler: " << error << '\n';
            return kExitError;
        }
        points = info.cost;
    }
    for (int i = 0; i < count; ++i) {
        if (i > 0)
            QThread::msleep(intervalMs);
        dss::events::Event event;
        event.id = QUuid::createUuid();
        event.type = QStringLiteral("twitch.reward_redeemed");
        event.time = QDateTime::currentDateTimeUtc();
        event.data = {{QStringLiteral("redemption_id"), QStringLiteral("vorfuehrung-") + QUuid::createUuid().toString(QUuid::WithoutBraces)},
                      {QStringLiteral("user_id"), QStringLiteral("0")},
                      {QStringLiteral("user_login"), QStringLiteral("vorfuehrung")},
                      {QStringLiteral("user_name"), QStringLiteral("Vorführung")},
                      {QStringLiteral("user_input"), QString()},
                      {QStringLiteral("reward_id"), dss::demoRewardId(*color)},
                      {QStringLiteral("reward_title"), QStringLiteral("Farbe: ") + dss::voteColorName(*color)},
                      {QStringLiteral("reward_cost"), *points},
                      {QStringLiteral("status"), QStringLiteral("unfulfilled")},
                      {QLatin1String(dss::events::kDemoField), true}};
        const std::optional<QJsonObject> reply =
            session.actionsRequest(QString::fromLatin1(dss::msg::kDemoEvent), {{QStringLiteral("event"), dss::events::eventToJson(event)}},
                                   QString::fromLatin1(dss::msg::kChangeResult), &error);
        dss::ChangeResult r;
        if (!reply || !dss::parseChangeResult(*reply, &r, &error)) {
            err() << "Fehler: " << error << '\n';
            return kExitError;
        }
        if (!r.ok) {
            if (r.code == QLatin1String(dss::err::kUnknownType))
                err() << "Fehler: Probelauf nur mit dss-core --vorfuehrung.\n";
            else
                err() << "Fehler: " << r.message << '\n';
            return kExitError;
        }
        out() << "Einlösung " << (i + 1) << " von " << count << ": " << dss::voteColorName(*color) << ", " << *points
              << " Punkte\n";
        out().flush();
    }
    return kExitOk;
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("dss-cli"));

    const QStringList rawArgs = QCoreApplication::arguments();
    if (rawArgs.contains(QLatin1String("--help")) || rawArgs.contains(QLatin1String("-h"))) {
        out() << usageText();
        return kExitOk;
    }
    if (rawArgs.contains(QLatin1String("--version"))) {
        out() << dss::versionLine(QStringLiteral("dss-cli")) << '\n';
        return kExitOk;
    }

    Arguments args;
    QString error;
    if (!parseArguments(rawArgs, &args, &error)) {
        err() << "Fehler: " << error << "\n\n" << usageText();
        return kExitUsage;
    }
    if (args.positional.isEmpty()) {
        err() << "Fehler: Befehl fehlt.\n\n" << usageText();
        return kExitUsage;
    }

    if (isActionCommand(args.positional.first())) {
        if (!args.dataDir.isEmpty()) {
            err() << "Fehler: --datenordner gilt nicht für das Aktionssystem (es läuft im Kern; "
                     "--verbindung wählt ihn).\n\n" << usageText();
            return kExitUsage;
        }
        const int rc = runActions(args);
        out().flush();
        err().flush();
        return rc;
    }
    if (args.real || args.count || args.importFinal || args.importOverwrite) {
        err() << "Fehler: --echt gilt nur für aktion-test, --zaehlen nur für variablen, --endgueltig und "
                 "--ueberschreiben nur für zuschauer-import.\n\n" << usageText();
        return kExitUsage;
    }
    // P16 A9: probelauf-chat; P16 B9: probelauf-farbe mit --anzahl und --abstand
    const bool demoChat = args.positional.first() == QLatin1String("probelauf-chat");
    const bool demoColor = args.positional.first() == QLatin1String("probelauf-farbe");
    if (!demoChat && args.demoPlatform) {
        err() << "Fehler: --plattform gilt nur für probelauf-chat.\n\n" << usageText();
        return kExitUsage;
    }
    if (!demoChat && !demoColor && (args.demoCount || args.demoIntervalMs)) {
        err() << "Fehler: --anzahl und --abstand gelten nur für probelauf-chat und probelauf-farbe.\n\n"
              << usageText();
        return kExitUsage;
    }
    if (args.colorCycle && args.positional.first() != QLatin1String("farbwahl-modus")) { // P17 B1
        err() << "Fehler: --runde gilt nur für farbwahl-modus.\n\n" << usageText();
        return kExitUsage;
    }
    if (args.colorFixedHue && args.positional.first() != QLatin1String("farbwahl-modus")) { // P17b-1
        err() << "Fehler: --farbton gilt nur für farbwahl-modus.\n\n" << usageText();
        return kExitUsage;
    }
    if (demoChat) {
        if (!args.dataDir.isEmpty() || args.follow || !args.eventTypes.isEmpty()) {
            err() << "Fehler: probelauf-chat geht an den laufenden Kern (--verbindung wählt ihn), ohne "
                     "--datenordner, --folgen und --typ.\n\n" << usageText();
            return kExitUsage;
        }
        const int rc = runDemoChat(args);
        out().flush();
        err().flush();
        return rc;
    }
    // P16 A12: youtube-status
    if (args.positional.first() == QLatin1String("youtube-status")) {
        if (!args.dataDir.isEmpty() || args.follow || !args.eventTypes.isEmpty()) {
            err() << "Fehler: youtube-status fragt den laufenden Kern (--verbindung wählt ihn), ohne "
                     "--datenordner, --folgen und --typ.\n\n" << usageText();
            return kExitUsage;
        }
        const int rc = runYouTubeStatus(args);
        out().flush();
        err().flush();
        return rc;
    }
    const bool events = args.positional.first() == QLatin1String("ereignisse");
    if (!events && (args.follow || !args.eventTypes.isEmpty())) {
        err() << "Fehler: --folgen und --typ gelten nur für ereignisse.\n\n" << usageText();
        return kExitUsage;
    }
    if (events) {
        if (!args.dataDir.isEmpty()) {
            err() << "Fehler: --datenordner gilt nicht für ereignisse (sie kommen vom Kern; "
                     "--verbindung wählt ihn).\n\n" << usageText();
            return kExitUsage;
        }
        const int rc = runEvents(args);
        out().flush();
        err().flush();
        return rc;
    }
    if (kCameraCommands.contains(args.positional.first())) {
        if (!args.dataDir.isEmpty()) {
            err() << "Fehler: --datenordner gilt nicht für den Kamera-Dienst (er geht über den Kern; "
                     "--verbindung wählt ihn).\n\n" << usageText();
            return kExitUsage;
        }
        const int rc = runCamera(args);
        out().flush();
        err().flush();
        return rc;
    }
    // P16 B6
    if (args.positional.first() == QLatin1String("farbwahl") || args.positional.first() == QLatin1String("farbwahl-zuruecksetzen")) {
        if (!args.dataDir.isEmpty()) {
            err() << "Fehler: --datenordner gilt nicht für die Farbwahl (sie läuft im Kern; "
                     "--verbindung wählt ihn).\n\n" << usageText();
            return kExitUsage;
        }
        const int rc = runColorVote(args);
        out().flush();
        err().flush();
        return rc;
    }
    // P16 B9
    if (args.positional.first() == QLatin1String("probelauf-farbe")) {
        if (!args.dataDir.isEmpty()) {
            err() << "Fehler: --datenordner gilt nicht für den Probelauf (er läuft im Kern; "
                     "--verbindung wählt ihn).\n\n" << usageText();
            return kExitUsage;
        }
        const int rc = runColorDemo(args);
        out().flush();
        err().flush();
        return rc;
    }
    // P17 B1
    if (args.positional.first() == QLatin1String("farbwahl-modus")) {
        if (!args.dataDir.isEmpty()) {
            err() << "Fehler: --datenordner gilt nicht für die Farbwahl (sie läuft im Kern; "
                     "--verbindung wählt ihn).\n\n" << usageText();
            return kExitUsage;
        }
        const int rc = runColorMode(args);
        out().flush();
        err().flush();
        return rc;
    }
    if (kSettingsCommands.contains(args.positional.first())) {
        const int rc = runSettings(args);
        out().flush();
        err().flush();
        return rc;
    }
    if (isMediaCommand(args.positional.first())) {
        if (!args.dataDir.isEmpty()) {
            err() << "Fehler: --datenordner gilt nicht für Änderungen der Medienliste (sie gehen an "
                     "den Kern; --verbindung wählt ihn).\n\n" << usageText();
            return kExitUsage;
        }
        const int rc = runMedia(args);
        out().flush();
        err().flush();
        return rc;
    }
    if (kLiveCommands.contains(args.positional.first())) {
        if (!args.dataDir.isEmpty()) {
            err() << "Fehler: --datenordner gilt nicht für live-Befehle (sie gehen an den Kern; "
                     "--verbindung wählt ihn).\n\n" << usageText();
            return kExitUsage;
        }
        const int rc = runLive(args);
        out().flush();
        err().flush();
        return rc;
    }
    if (!args.connection.isEmpty()) {
        err() << "Fehler: --verbindung gilt nur für einstellungen, einstellung-port, "
                 "einstellung-adresse, einstellung-twitch-client-id, ereignisse, die Änderungen der "
                 "Medienliste und live.\n\n" << usageText();
        return kExitUsage;
    }

    const QString dataDir = args.dataDir.isEmpty() ? dss::defaultDataDir() : args.dataDir;
    const bool readOnly = kReadOnlyCommands.contains(args.positional.first());
    // Änderungen nur mit der Sperre, die sonst der Kern hält (bis zum Ende des Befehls).
    dss::DataLock lock(dataDir);
    if (!readOnly) {
        qint64 pid = 0;
        if (!lock.tryLock(&error, &pid)) {
            err() << "Fehler: " << error << ".\n"
                  << "Solange der Kern läuft, ändert nur er die Overlays; dss-cli darf dann nur "
                     "anzeigen (overlay-liste, quelle-liste).\n"
                  << "Kern anhalten:  systemctl --user stop " << dss::coreUnitName() << '\n'
                  << "Danach den Befehl wiederholen und den Kern wieder starten:  "
                     "systemctl --user start "
                  << dss::coreUnitName() << '\n';
            if (pid > 0)
                err() << "(Läuft der Kern ohne Dienst, mit «kill " << pid << "» beenden.)\n";
            return kExitLocked;
        }
    }

    dss::OverlayStore store(dataDir);
#if DSS_MEDIA_SIZE
    // Grösse neuer Bild- und Videoquellen aus der Datei wie im Kern (P09, Entscheid 6)
    store.setMediaSizeReader(dss::readMediaSize);
    store.setVideoCodecReader(dss::readVideoCodec); // P10b: Format in medien-liste
#endif
    if (!store.load(&error, readOnly ? dss::OverlayStore::LoadMode::ReadOnly
                                     : dss::OverlayStore::LoadMode::ReadWrite)) {
        err() << "Fehler: Datenordner " << store.dataDir() << ": " << error << '\n';
        return kExitError;
    }
    // Kaputte Dateien und fehlende Mediendateien melden, die übrigen Overlays sind nutzbar.
    for (const QString &e : store.loadErrors())
        err() << "Fehler beim Laden: " << e << '\n';
    for (const QString &w : store.loadWarnings())
        err() << "Warnung: " << w << '\n';

    Cli cli(&store, args);
    const int rc = cli.run();
    out().flush();
    err().flush();
    return rc;
}
