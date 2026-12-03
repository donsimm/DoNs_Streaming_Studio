#include "coresettings.h"

#include "systemstats.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkInterface>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTimer>

#include <algorithm>

namespace dss {

namespace {

constexpr char kSection[] = "overlay-server";
constexpr char kPortKey[] = "port";
constexpr char kAddressKey[] = "adresse-im-heimnetz";
// P10c: Verbindung zu OBS
constexpr char kObsSection[] = "obs";
constexpr char kObsEnabledKey[] = "aktiv";
constexpr char kObsHostKey[] = "adresse";
constexpr char kObsPortKey[] = "port";
// P13: Anbindung an Twitch
constexpr char kTwitchSection[] = "twitch";
constexpr char kTwitchEnabledKey[] = "aktiv";
constexpr char kTwitchClientIdKey[] = "client-id";
// P15 d2: Kamera-Dienst auf dem Streaming-PC
constexpr char kCameraSection[] = "kamera-dienst";
constexpr char kCameraEnabledKey[] = "aktiv";
constexpr char kCameraHostKey[] = "adresse";
constexpr char kCameraPortKey[] = "port";
// P16 A12: Anbindung an YouTube
constexpr char kYouTubeSection[] = "youtube";
constexpr char kYouTubeEnabledKey[] = "aktiv";
constexpr char kYouTubeClientIdKey[] = "client-id";
constexpr char kYouTubeQuotaKey[] = "kontingent";
// P16 B6: Farbwahl mit Kanalpunkten (Plan P16, 5.3)
constexpr char kColorVoteSection[] = "farbwahl";
constexpr char kColorVoteCostKey[] = "kosten";
constexpr char kColorVoteHalfLifeKey[] = "halbwertszeit_min";
constexpr char kColorModeKey[] = "modus";      // P17 B1
constexpr char kColorCycleKey[] = "runde_min";
constexpr char kColorFixedHueKey[] = "farbton"; // P17b-1
constexpr char kYes[] = "ja";
constexpr char kNo[] = "nein";
// P12b b3: Abschnitt je Zweck des Tons (kAudioPurposes)
constexpr char kAudioOutputKey[] = "ausgang";
constexpr char kAudioOffsetKey[] = "versatz_ms";

// Kennung des Zwecks zum Abschnitt; leer, wenn der Abschnitt kein Zweck ist
QString audioPurposeOfSection(const QString &section)
{
    for (const AudioPurpose &p : kAudioPurposes)
        if (section == QLatin1String(p.section))
            return QString::fromLatin1(p.id);
    return {};
}

} // namespace

QStringList audioPurposeIds()
{
    QStringList ids;
    for (const AudioPurpose &p : kAudioPurposes)
        ids.append(QString::fromLatin1(p.id));
    return ids;
}

QMap<QString, AudioRoute> CoreSettings::defaultAudioRoutes()
{
    QMap<QString, AudioRoute> routes;
    for (const AudioPurpose &p : kAudioPurposes)
        routes.insert(QString::fromLatin1(p.id), AudioRoute());
    return routes;
}

CoreSettings defaultCoreSettings(Edition edition)
{
    CoreSettings s;
    s.port = edition == Edition::Installed ? 8080 : 8081;
    return s;
}

QString coreSettingsPath(Edition edition)
{
    return configDir(edition) + QStringLiteral("/kern.ini");
}

QString validatePort(int port)
{
    if (port < kPortMin || port > kPortMax)
        return QStringLiteral("Port %1 ungültig, erlaubt sind %2 bis %3.")
            .arg(port).arg(kPortMin).arg(kPortMax);
    return {};
}

QString validateHomeAddress(const QString &address)
{
    if (address.isEmpty())
        return {};
    // Nur die übliche Schreibweise; QHostAddress nähme auch «1» oder «192.0.2» an (inet_aton).
    static const QRegularExpression form(QStringLiteral(
        "\\A(0|[1-9][0-9]{0,2})\\.(0|[1-9][0-9]{0,2})\\.(0|[1-9][0-9]{0,2})\\.(0|[1-9][0-9]{0,2})\\z"));
    const QRegularExpressionMatch m = form.match(address);
    bool ok = m.hasMatch();
    for (int i = 1; ok && i <= 4; ++i)
        ok = m.captured(i).toInt() <= 255;
    if (!ok)
        return QStringLiteral("Adresse «%1» ungültig, erwartet ist eine IPv4-Adresse wie 192.0.2.9.")
            .arg(address);
    const int first = m.captured(1).toInt();
    if (address == QLatin1String("0.0.0.0") || first == 127 || first >= 224)
        return QStringLiteral("Adresse %1 ist keine Adresse im Heimnetz (nicht 0.0.0.0, 127.x.x.x, "
                              "224.0.0.0 bis 255.255.255.255).")
            .arg(address);
    return {};
}

namespace {

// Rechnername oder IPv4-Adresse an einem anderen PC (OBS, Kamera-Dienst)
bool isRemoteHostForm(const QString &host)
{
    static const QRegularExpression form(QStringLiteral("\\A[A-Za-z0-9]([A-Za-z0-9.-]*[A-Za-z0-9])?\\z"));
    return host.isEmpty() || form.match(host).hasMatch();
}

} // namespace

QString validateObsHost(const QString &host)
{
    if (!isRemoteHostForm(host))
        return QStringLiteral("Adresse von OBS «%1» ungültig, erwartet ist eine Adresse wie 192.0.2.116.")
            .arg(host);
    return {};
}

QString validateObsPort(int port)
{
    if (port < kObsPortMin || port > kObsPortMax)
        return QStringLiteral("Port von OBS %1 ungültig, erlaubt sind %2 bis %3.")
            .arg(port).arg(kObsPortMin).arg(kObsPortMax);
    return {};
}

QString validateCameraHost(const QString &host)
{
    if (!isRemoteHostForm(host))
        return QStringLiteral("Adresse des Kamera-Dienstes «%1» ungültig, erwartet ist eine Adresse wie 192.0.2.30.")
            .arg(host);
    return {};
}

QString validateCameraPort(int port)
{
    if (port < kObsPortMin || port > kObsPortMax)
        return QStringLiteral("Port des Kamera-Dienstes %1 ungültig, erlaubt sind %2 bis %3.")
            .arg(port).arg(kObsPortMin).arg(kObsPortMax);
    return {};
}

QString validateCameraCombination(bool enabled, const QString &host)
{
    if (enabled && host.isEmpty())
        return QStringLiteral("«Mit dem Kamera-Dienst verbinden» braucht die Adresse des Kamera-Dienstes.");
    return {};
}

QString validateColorVoteCost(int cost)
{
    if (cost < kColorVoteMinCost || cost > kColorVoteMaxCost)
        return QStringLiteral("Kosten der Farbwahl %1 ungültig, erlaubt sind %2 bis %3 Kanalpunkte.")
            .arg(cost).arg(kColorVoteMinCost).arg(kColorVoteMaxCost);
    return {};
}

QString validateColorVoteHalfLife(int minutes)
{
    if (minutes < kColorVoteMinHalfLifeMinutes || minutes > kColorVoteMaxHalfLifeMinutes)
        return QStringLiteral("Halbwertszeit der Farbwahl %1 min ungültig, erlaubt sind %2 bis %3 min.")
            .arg(minutes).arg(kColorVoteMinHalfLifeMinutes).arg(kColorVoteMaxHalfLifeMinutes);
    return {};
}

QString validateColorCycle(int minutes)
{
    if (minutes < kReglerCycleMinMinutes || minutes > kReglerCycleMaxMinutes)
        return QStringLiteral("Runde des Durchlaufs %1 min ungültig, erlaubt sind %2 bis %3 min.")
            .arg(minutes).arg(kReglerCycleMinMinutes).arg(kReglerCycleMaxMinutes);
    return {};
}

QString validateObsCombination(bool enabled, const QString &host)
{
    if (enabled && host.isEmpty())
        return QStringLiteral("«Mit OBS verbinden» braucht die Adresse von OBS.");
    return {};
}

QString validateTwitchClientId(const QString &clientId)
{
    static const QRegularExpression form(QStringLiteral("\\A[A-Za-z0-9]*\\z"));
    if (clientId.size() > kTwitchClientIdMaxLength || !form.match(clientId).hasMatch())
        return QStringLiteral("Client-ID von Twitch ungültig: nur Buchstaben und Ziffern, höchstens %1 Zeichen.")
            .arg(kTwitchClientIdMaxLength);
    return {};
}

QString validateTwitchCombination(bool enabled, const QString &clientId)
{
    if (enabled && clientId.isEmpty())
        return QStringLiteral("«Mit Twitch verbinden» braucht die Client-ID.");
    return {};
}

QString validateYouTubeClientId(const QString &clientId)
{
    static const QRegularExpression form(QStringLiteral("\\A[A-Za-z0-9._-]*\\z"));
    if (clientId.size() > kYouTubeClientIdMaxLength || !form.match(clientId).hasMatch())
        return QStringLiteral("Client-ID von Google ungültig: nur Buchstaben, Ziffern, «.», «-» und «_», höchstens %1 "
                              "Zeichen.")
            .arg(kYouTubeClientIdMaxLength);
    return {};
}

QString validateYouTubeCombination(bool enabled, const QString &clientId)
{
    if (enabled && clientId.isEmpty())
        return QStringLiteral("«Mit YouTube verbinden» braucht die Client-ID.");
    return {};
}

QString validateYouTubeQuota(int quota)
{
    if (quota < kYouTubeQuotaMin || quota > kYouTubeQuotaMax)
        return QStringLiteral("Tageskontingent %1 ungültig, erlaubt sind %2 bis %3 Einheiten.")
            .arg(quota).arg(kYouTubeQuotaMin).arg(kYouTubeQuotaMax);
    return {};
}

QString validateAudioOutput(const QString &output)
{
    if (output.size() > kAudioOutputMaxLength)
        return QStringLiteral("Name des Ausgangs zu lang (%1 Zeichen, höchstens %2).")
            .arg(output.size()).arg(kAudioOutputMaxLength);
    const bool control = std::any_of(output.begin(), output.end(), [](QChar c) { return c.category() == QChar::Other_Control; });
    if (control || output != output.trimmed())
        return QStringLiteral("Name des Ausgangs «%1» ungültig (Steuerzeichen oder Leerzeichen am Rand).")
            .arg(QString(output).replace(QLatin1Char('\n'), QLatin1Char(' ')));
    return {};
}

QString validateAudioOffset(int offsetMs)
{
    if (offsetMs < kAudioOffsetMinMs || offsetMs > kAudioOffsetMaxMs)
        return QStringLiteral("Versatz %1 ms ungültig, erlaubt sind %2 bis %3 ms.")
            .arg(offsetMs).arg(kAudioOffsetMinMs).arg(kAudioOffsetMaxMs);
    return {};
}

bool parseCoreSettings(const QByteArray &text, const CoreSettings &defaults, CoreSettings *settings,
                       QString *error)
{
    CoreSettings s = defaults;
    QString section;
    QSet<QString> seen;
    const QList<QByteArray> lines = text.split('\n');
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const QString line = QString::fromUtf8(lines.at(i)).trimmed();
        const auto fail = [&](const QString &what) {
            *error = QStringLiteral("Zeile %1: %2").arg(i + 1).arg(what);
            return false;
        };
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            section = line.mid(1, line.size() - 2).trimmed();
            if (section != QLatin1String(kSection) && section != QLatin1String(kObsSection)
                && section != QLatin1String(kTwitchSection) && section != QLatin1String(kCameraSection)
                && section != QLatin1String(kYouTubeSection) && section != QLatin1String(kColorVoteSection)
                && audioPurposeOfSection(section).isEmpty())
                return fail(QStringLiteral("unbekannter Abschnitt [%1]").arg(section));
            continue;
        }
        const qsizetype eq = line.indexOf(QLatin1Char('='));
        if (eq < 0)
            return fail(QStringLiteral("«%1» ist keine Angabe der Form Name=Wert").arg(line));
        const QString key = line.left(eq).trimmed();
        const QString value = line.mid(eq + 1).trimmed();
        if (section.isEmpty())
            return fail(QStringLiteral("«%1» steht vor [%2]").arg(key, QLatin1String(kSection)));
        if (seen.contains(section + QLatin1Char('/') + key))
            return fail(QStringLiteral("«%1» doppelt").arg(key));
        seen.insert(section + QLatin1Char('/') + key);
        if (const QString purpose = audioPurposeOfSection(section); !purpose.isEmpty()) {
            AudioRoute &route = s.audioRoutes[purpose];
            if (key == QLatin1String(kAudioOutputKey)) {
                if (const QString e = validateAudioOutput(value); !e.isEmpty())
                    return fail(e);
                route.output = value;
            } else if (key == QLatin1String(kAudioOffsetKey)) {
                bool number = false;
                const int offset = value.toInt(&number);
                if (!number)
                    return fail(QStringLiteral("Versatz «%1» ist keine ganze Zahl").arg(value));
                if (const QString e = validateAudioOffset(offset); !e.isEmpty())
                    return fail(e);
                route.offsetMs = offset;
            } else {
                return fail(QStringLiteral("unbekannte Angabe «%1»").arg(key));
            }
        } else if (section == QLatin1String(kObsSection)) {
            if (key == QLatin1String(kObsEnabledKey)) {
                if (value != QLatin1String(kYes) && value != QLatin1String(kNo))
                    return fail(QStringLiteral("«%1» muss ja oder nein sein, nicht «%2»").arg(key, value));
                s.obsEnabled = value == QLatin1String(kYes);
            } else if (key == QLatin1String(kObsHostKey)) {
                if (const QString e = validateObsHost(value); !e.isEmpty())
                    return fail(e);
                s.obsHost = value;
            } else if (key == QLatin1String(kObsPortKey)) {
                bool number = false;
                const int port = value.toInt(&number);
                if (!number)
                    return fail(QStringLiteral("Port von OBS «%1» ist keine ganze Zahl").arg(value));
                if (const QString e = validateObsPort(port); !e.isEmpty())
                    return fail(e);
                s.obsPort = port;
            } else {
                return fail(QStringLiteral("unbekannte Angabe «%1»").arg(key));
            }
        } else if (section == QLatin1String(kTwitchSection)) {
            if (key == QLatin1String(kTwitchEnabledKey)) {
                if (value != QLatin1String(kYes) && value != QLatin1String(kNo))
                    return fail(QStringLiteral("«%1» muss ja oder nein sein, nicht «%2»").arg(key, value));
                s.twitchEnabled = value == QLatin1String(kYes);
            } else if (key == QLatin1String(kTwitchClientIdKey)) {
                if (const QString e = validateTwitchClientId(value); !e.isEmpty())
                    return fail(e);
                s.twitchClientId = value;
            } else {
                return fail(QStringLiteral("unbekannte Angabe «%1»").arg(key));
            }
        } else if (section == QLatin1String(kCameraSection)) {
            if (key == QLatin1String(kCameraEnabledKey)) {
                if (value != QLatin1String(kYes) && value != QLatin1String(kNo))
                    return fail(QStringLiteral("«%1» muss ja oder nein sein, nicht «%2»").arg(key, value));
                s.cameraEnabled = value == QLatin1String(kYes);
            } else if (key == QLatin1String(kCameraHostKey)) {
                if (const QString e = validateCameraHost(value); !e.isEmpty())
                    return fail(e);
                s.cameraHost = value;
            } else if (key == QLatin1String(kCameraPortKey)) {
                bool number = false;
                const int port = value.toInt(&number);
                if (!number)
                    return fail(QStringLiteral("Port des Kamera-Dienstes «%1» ist keine ganze Zahl").arg(value));
                if (const QString e = validateCameraPort(port); !e.isEmpty())
                    return fail(e);
                s.cameraPort = port;
            } else {
                return fail(QStringLiteral("unbekannte Angabe «%1»").arg(key));
            }
        } else if (section == QLatin1String(kYouTubeSection)) {
            if (key == QLatin1String(kYouTubeEnabledKey)) {
                if (value != QLatin1String(kYes) && value != QLatin1String(kNo))
                    return fail(QStringLiteral("«%1» muss ja oder nein sein, nicht «%2»").arg(key, value));
                s.youtubeEnabled = value == QLatin1String(kYes);
            } else if (key == QLatin1String(kYouTubeClientIdKey)) {
                if (const QString e = validateYouTubeClientId(value); !e.isEmpty())
                    return fail(e);
                s.youtubeClientId = value;
            } else if (key == QLatin1String(kYouTubeQuotaKey)) {
                bool number = false;
                const int quota = value.toInt(&number);
                if (!number)
                    return fail(QStringLiteral("Kontingent «%1» ist keine ganze Zahl").arg(value));
                if (const QString e = validateYouTubeQuota(quota); !e.isEmpty())
                    return fail(e);
                s.youtubeQuota = quota;
            } else {
                return fail(QStringLiteral("unbekannte Angabe «%1»").arg(key));
            }
        } else if (section == QLatin1String(kColorVoteSection)) { // P16 B6
            bool number = false;
            const int n = value.toInt(&number);
            if (key == QLatin1String(kColorVoteCostKey)) {
                if (!number)
                    return fail(QStringLiteral("Kosten «%1» sind keine ganze Zahl").arg(value));
                if (const QString e = validateColorVoteCost(n); !e.isEmpty())
                    return fail(e);
                s.colorVoteCost = n;
            } else if (key == QLatin1String(kColorVoteHalfLifeKey)) {
                if (!number)
                    return fail(QStringLiteral("Halbwertszeit «%1» ist keine ganze Zahl").arg(value));
                if (const QString e = validateColorVoteHalfLife(n); !e.isEmpty())
                    return fail(e);
                s.colorVoteHalfLifeMinutes = n;
            } else if (key == QLatin1String(kColorModeKey)) { // P17 B1
                const std::optional<ReglerMode> mode = reglerModeFromIniKey(value);
                if (!mode)
                    return fail(QStringLiteral("Modus «%1» muss kanalpunkte, automatisch oder fest sein").arg(value));
                s.colorMode = *mode;
            } else if (key == QLatin1String(kColorFixedHueKey)) { // P17b-1
                bool hueNumber = false;
                const double hue = value.toDouble(&hueNumber);
                if (!hueNumber)
                    return fail(QStringLiteral("Farbton «%1» ist keine Zahl").arg(value));
                if (const QString e = validateReglerFixedHue(hue); !e.isEmpty())
                    return fail(e);
                s.colorFixedHue = hue;
            } else if (key == QLatin1String(kColorCycleKey)) {
                if (!number)
                    return fail(QStringLiteral("Runde «%1» ist keine ganze Zahl").arg(value));
                if (const QString e = validateColorCycle(n); !e.isEmpty())
                    return fail(e);
                s.colorCycleMinutes = n;
            } else {
                return fail(QStringLiteral("unbekannte Angabe «%1»").arg(key));
            }
        } else if (key == QLatin1String(kPortKey)) {
            bool number = false;
            const int port = value.toInt(&number);
            if (!number)
                return fail(QStringLiteral("Port «%1» ist keine ganze Zahl").arg(value));
            if (const QString e = validatePort(port); !e.isEmpty())
                return fail(e);
            s.port = port;
        } else if (key == QLatin1String(kAddressKey)) {
            if (const QString e = validateHomeAddress(value); !e.isEmpty())
                return fail(e);
            s.homeAddress = value;
        } else {
            return fail(QStringLiteral("unbekannte Angabe «%1»").arg(key));
        }
    }
    if (const QString e = validateObsCombination(s.obsEnabled, s.obsHost); !e.isEmpty()) {
        *error = e;
        return false;
    }
    if (const QString e = validateTwitchCombination(s.twitchEnabled, s.twitchClientId); !e.isEmpty()) {
        *error = e;
        return false;
    }
    if (const QString e = validateCameraCombination(s.cameraEnabled, s.cameraHost); !e.isEmpty()) {
        *error = e;
        return false;
    }
    if (const QString e = validateYouTubeCombination(s.youtubeEnabled, s.youtubeClientId); !e.isEmpty()) {
        *error = e;
        return false;
    }
    *settings = s;
    return true;
}

QByteArray serializeCoreSettings(const CoreSettings &settings)
{
    QByteArray text;
    text += "# Einstellungen des Kerns von DoNs Streaming Studio. Nur der Kern schreibt diese Datei;\n"
            "# ändern im Fenster unter «Werkzeuge → Einstellungen …» oder mit dss-cli.\n"
            "# port: Port des Overlay-Servers (" + QByteArray::number(kPortMin) + " bis "
            + QByteArray::number(kPortMax) + ").\n"
            "# adresse-im-heimnetz: IPv4-Adresse des Studio-PCs im Heimnetz; leer = beim nächsten\n"
            "# Start aus der Standardroute eintragen.\n"
            "# [obs]: aktiv ja oder nein, Adresse und Port von obs-websocket auf dem Streaming-PC. Das\n"
            "# Passwort steht nicht hier, sondern verschlüsselt in obs-passwort.cred.\n"
            "# [ton-video]: Ausgang für den Ton der Videos (Name in PipeWire, leer = kein Ton) und\n"
            "# versatz_ms (" + QByteArray::number(kAudioOffsetMinMs) + " bis "
            + QByteArray::number(kAudioOffsetMaxMs) + "): Weg des Tons hinter dem Ausgang, so viel früher spielt der Kern.\n"
            "# [ton-aktionen]: Ausgang für die Töne des Chat-Bots; versatz_ms wirkt dort nicht.\n"
            "# [twitch]: aktiv ja oder nein, Client-ID der App bei Twitch. Token und Client Secret stehen\n"
            "# nicht hier, sondern verschlüsselt in twitch-token.cred, twitch-bot-token.cred und\n"
            "# twitch-client-secret.cred.\n"
            "# [kamera-dienst]: aktiv ja oder nein, Adresse und Port des Kamera-Dienstes auf dem\n"
            "# Streaming-PC (docs/09-kamera-dienst.md).\n"
            "# [youtube]: aktiv ja oder nein, Client-ID der App bei Google, kontingent: Tagesgrenze in\n"
            "# Einheiten (" + QByteArray::number(kYouTubeQuotaMin) + " bis " + QByteArray::number(kYouTubeQuotaMax)
            + "). Token und Client Secret stehen nicht hier, sondern verschlüsselt in\n"
            "# youtube-token.cred und youtube-client-secret.cred.\n"
            "# [farbwahl]: kosten der sechs Belohnungen «Farbe: …» in Kanalpunkten und halbwertszeit_min\n"
            "# (" + QByteArray::number(kColorVoteMinHalfLifeMinutes) + " bis "
            + QByteArray::number(kColorVoteMaxHalfLifeMinutes) + "), nach der eine Stimme noch halb zählt;\n"
            "# modus kanalpunkte, automatisch (der Regler läuft durch den Farbkreis) oder fest (der Regler\n"
            "# steht auf farbton), runde_min (" + QByteArray::number(kReglerCycleMinMinutes) + " bis "
            + QByteArray::number(kReglerCycleMaxMinutes) + "): Minuten für eine Runde im Modus automatisch,\n"
            "# farbton (0 bis 359.5 in Schritten von 0.5): Farbton in Grad im Modus fest.\n";
    text += '[' + QByteArray(kSection) + "]\n";
    text += QByteArray(kPortKey) + '=' + QByteArray::number(settings.port) + '\n';
    text += QByteArray(kAddressKey) + '=' + settings.homeAddress.toUtf8() + '\n';
    text += '[' + QByteArray(kObsSection) + "]\n";
    text += QByteArray(kObsEnabledKey) + '=' + (settings.obsEnabled ? kYes : kNo) + '\n';
    text += QByteArray(kObsHostKey) + '=' + settings.obsHost.toUtf8() + '\n';
    text += QByteArray(kObsPortKey) + '=' + QByteArray::number(settings.obsPort) + '\n';
    for (const AudioPurpose &p : kAudioPurposes) {
        const AudioRoute route = settings.audioRoutes.value(QString::fromLatin1(p.id));
        text += '[' + QByteArray(p.section) + "]\n";
        text += QByteArray(kAudioOutputKey) + '=' + route.output.toUtf8() + '\n';
        text += QByteArray(kAudioOffsetKey) + '=' + QByteArray::number(route.offsetMs) + '\n';
    }
    text += '[' + QByteArray(kTwitchSection) + "]\n";
    text += QByteArray(kTwitchEnabledKey) + '=' + (settings.twitchEnabled ? kYes : kNo) + '\n';
    text += QByteArray(kTwitchClientIdKey) + '=' + settings.twitchClientId.toUtf8() + '\n';
    text += '[' + QByteArray(kCameraSection) + "]\n";
    text += QByteArray(kCameraEnabledKey) + '=' + (settings.cameraEnabled ? kYes : kNo) + '\n';
    text += QByteArray(kCameraHostKey) + '=' + settings.cameraHost.toUtf8() + '\n';
    text += QByteArray(kCameraPortKey) + '=' + QByteArray::number(settings.cameraPort) + '\n';
    text += '[' + QByteArray(kYouTubeSection) + "]\n";
    text += QByteArray(kYouTubeEnabledKey) + '=' + (settings.youtubeEnabled ? kYes : kNo) + '\n';
    text += QByteArray(kYouTubeClientIdKey) + '=' + settings.youtubeClientId.toUtf8() + '\n';
    text += QByteArray(kYouTubeQuotaKey) + '=' + QByteArray::number(settings.youtubeQuota) + '\n';
    text += '[' + QByteArray(kColorVoteSection) + "]\n";
    text += QByteArray(kColorVoteCostKey) + '=' + QByteArray::number(settings.colorVoteCost) + '\n';
    text += QByteArray(kColorVoteHalfLifeKey) + '=' + QByteArray::number(settings.colorVoteHalfLifeMinutes) + '\n';
    text += QByteArray(kColorModeKey) + '=' + reglerModeIniKey(settings.colorMode).toLatin1() + '\n';
    text += QByteArray(kColorCycleKey) + '=' + QByteArray::number(settings.colorCycleMinutes) + '\n';
    text += QByteArray(kColorFixedHueKey) + '=' + QByteArray::number(settings.colorFixedHue) + '\n';
    return text;
}

QString homeAddressFromRoute(const QByteArray &routeText,
                             const std::function<QList<QHostAddress>(const QString &)> &addressesOf,
                             QString *interface, QString *reason)
{
    const QString iface = defaultRouteInterface(routeText);
    if (interface)
        *interface = iface;
    if (iface.isEmpty()) {
        if (reason)
            *reason = QStringLiteral("keine Standardroute mit IPv4");
        return {};
    }
    for (const QHostAddress &a : addressesOf(iface)) {
        if (a.protocol() != QAbstractSocket::IPv4Protocol || a.isLoopback() || a.isLinkLocal())
            continue;
        return a.toString();
    }
    if (reason)
        *reason = QStringLiteral("Netzwerkkarte %1 der Standardroute hat keine IPv4-Adresse").arg(iface);
    return {};
}

QString detectHomeAddress(QString *interface, QString *reason)
{
    QFile route(QStringLiteral("/proc/net/route"));
    const QByteArray text = route.open(QIODevice::ReadOnly) ? route.readAll() : QByteArray();
    return homeAddressFromRoute(text, [](const QString &name) {
        QList<QHostAddress> list;
        for (const QNetworkAddressEntry &e : QNetworkInterface::interfaceFromName(name).addressEntries())
            list.append(e.ip());
        return list;
    }, interface, reason);
}

QStringList localIpv4Addresses()
{
    QStringList result;
    for (const QHostAddress &a : QNetworkInterface::allAddresses()) {
        if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback())
            result.append(a.toString());
    }
    result.sort();
    result.removeDuplicates();
    return result;
}

QString checkLocalAddress(const QString &address, const QStringList &localAddresses)
{
    if (address.isEmpty() || localAddresses.contains(address))
        return {};
    if (localAddresses.isEmpty())
        return QStringLiteral("%1 gehört nicht zu diesem PC. Dieser PC hat gerade keine IPv4-Adresse "
                              "ausser 127.0.0.1 (Netzwerkkabel?).").arg(address);
    return QStringLiteral("%1 gehört nicht zu diesem PC. Adressen dieses PCs: %2.")
        .arg(address, localAddresses.join(QStringLiteral(", ")));
}

QString invalidSettingsPath(const QString &path, const QDateTime &when)
{
    return path + QStringLiteral(".ungueltig-") + when.toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss"));
}

CoreSettingsStore::CoreSettingsStore(const QString &path, const CoreSettings &defaults,
                                     AddressDetector detector, LocalAddresses localAddresses)
    : m_path(path), m_defaults(defaults), m_detector(std::move(detector)),
      m_localAddresses(std::move(localAddresses)), m_settings(defaults)
{
}

bool CoreSettingsStore::fillHomeAddress(CoreSettings *settings, QStringList *log, QStringList *warnings)
{
    QString iface;
    QString reason;
    const QString address = m_detector(&iface, &reason);
    if (address.isEmpty()) {
        warnings->append(QStringLiteral("Einstellungen: %1, Adresse im Heimnetz bleibt leer").arg(reason));
        return false;
    }
    settings->homeAddress = address;
    log->append(QStringLiteral("Einstellungen: Adresse im Heimnetz %1 eingetragen (Netzwerkkarte "
                               "%2 der Standardroute)").arg(address, iface));
    return true;
}

void CoreSettingsStore::load(QStringList *log, QStringList *warnings)
{
    m_settings = m_defaults;
    m_fileError.clear();
    bool exists = QFileInfo::exists(m_path);
    if (exists) {
        QFile file(m_path);
        CoreSettings read;
        QString error;
        if (!file.open(QIODevice::ReadOnly)) {
            m_fileError = QStringLiteral("%1 nicht lesbar (%2)").arg(m_path, file.errorString());
        } else if (!parseCoreSettings(file.readAll(), m_defaults, &read, &error)) {
            m_fileError = QStringLiteral("%1 ungültig: %2").arg(m_path, error);
        } else {
            m_settings = read;
        }
        if (!m_fileError.isEmpty()) {
            // Meldungen der Prüfung enden mit Punkt; hier folgt noch ein Satz.
            if (m_fileError.endsWith(QLatin1Char('.')))
                m_fileError.chop(1);
            warnings->append(m_fileError + QStringLiteral(". Es gelten die Standardwerte; die Datei "
                                                          "bleibt unverändert, bis sie von Hand "
                                                          "repariert ist."));
            return;
        }
    }
    bool changed = !exists;
    // Einmal ermitteln und festschreiben (Entscheid 2026-11-03); danach nicht mehr neu.
    if (m_settings.homeAddress.isEmpty() && fillHomeAddress(&m_settings, log, warnings))
        changed = true;
    if (changed) {
        QString error;
        if (!write(m_settings, &error))
            warnings->append(QStringLiteral("Einstellungen nicht gespeichert: ") + error);
        else if (!exists)
            log->append(QStringLiteral("Einstellungen: %1 angelegt").arg(m_path));
    }
    log->append(QStringLiteral("Einstellungen: Port %1, Adresse im Heimnetz %2 (%3)")
                    .arg(m_settings.port)
                    .arg(m_settings.homeAddress.isEmpty() ? QStringLiteral("leer") : m_settings.homeAddress,
                         m_path));
}

bool CoreSettingsStore::change(std::optional<int> port, std::optional<QString> homeAddress,
                               QString *error)
{
    return change(CoreSettingsChange{port, homeAddress, {}, {}, {}}, error);
}

std::optional<CoreSettings> CoreSettingsStore::applied(const CoreSettingsChange &change, QString *error) const
{
    const auto fail = [error](const QString &message) {
        *error = message;
        return std::optional<CoreSettings>();
    };
    if (!m_fileError.isEmpty())
        return fail(QStringLiteral("Einstellungen nicht änderbar: %1. «Auf Standardwerte zurücksetzen» "
                                   "oder die Datei von Hand reparieren.").arg(m_fileError));
    if (change.isEmpty())
        return fail(QStringLiteral("Keine Einstellung angegeben."));
    CoreSettings next = m_settings;
    if (change.port) {
        if (const QString e = validatePort(*change.port); !e.isEmpty())
            return fail(e);
        next.port = *change.port;
    }
    if (change.homeAddress) {
        if (const QString e = validateHomeAddress(*change.homeAddress); !e.isEmpty())
            return fail(e);
        // Punkt 78: nur eine Adresse, die eine Netzwerkkarte dieses PCs gerade hat (die
        // bisherige darf bleiben, auch wenn das Kabel gerade fehlt).
        if (*change.homeAddress != m_settings.homeAddress) {
            if (const QString e = checkLocalAddress(*change.homeAddress, m_localAddresses()); !e.isEmpty())
                return fail(e);
        }
        next.homeAddress = *change.homeAddress;
    }
    if (change.obsHost) {
        if (const QString e = validateObsHost(*change.obsHost); !e.isEmpty())
            return fail(e);
        next.obsHost = *change.obsHost;
    }
    if (change.obsPort) {
        if (const QString e = validateObsPort(*change.obsPort); !e.isEmpty())
            return fail(e);
        next.obsPort = *change.obsPort;
    }
    if (change.obsEnabled)
        next.obsEnabled = *change.obsEnabled;
    if (const QString e = validateObsCombination(next.obsEnabled, next.obsHost); !e.isEmpty())
        return fail(e);
    if (change.twitchClientId) {
        if (const QString e = validateTwitchClientId(*change.twitchClientId); !e.isEmpty())
            return fail(e);
        next.twitchClientId = *change.twitchClientId;
    }
    if (change.twitchEnabled)
        next.twitchEnabled = *change.twitchEnabled;
    if (const QString e = validateTwitchCombination(next.twitchEnabled, next.twitchClientId); !e.isEmpty())
        return fail(e);
    // P15 d2
    if (change.cameraHost) {
        if (const QString e = validateCameraHost(*change.cameraHost); !e.isEmpty())
            return fail(e);
        next.cameraHost = *change.cameraHost;
    }
    if (change.cameraPort) {
        if (const QString e = validateCameraPort(*change.cameraPort); !e.isEmpty())
            return fail(e);
        next.cameraPort = *change.cameraPort;
    }
    if (change.cameraEnabled)
        next.cameraEnabled = *change.cameraEnabled;
    if (const QString e = validateCameraCombination(next.cameraEnabled, next.cameraHost); !e.isEmpty())
        return fail(e);
    // P16 A12
    if (change.youtubeClientId) {
        if (const QString e = validateYouTubeClientId(*change.youtubeClientId); !e.isEmpty())
            return fail(e);
        next.youtubeClientId = *change.youtubeClientId;
    }
    if (change.youtubeQuota) {
        if (const QString e = validateYouTubeQuota(*change.youtubeQuota); !e.isEmpty())
            return fail(e);
        next.youtubeQuota = *change.youtubeQuota;
    }
    if (change.youtubeEnabled)
        next.youtubeEnabled = *change.youtubeEnabled;
    if (const QString e = validateYouTubeCombination(next.youtubeEnabled, next.youtubeClientId); !e.isEmpty())
        return fail(e);
    // P16 B6
    if (change.colorVoteCost) {
        if (const QString e = validateColorVoteCost(*change.colorVoteCost); !e.isEmpty())
            return fail(e);
        next.colorVoteCost = *change.colorVoteCost;
    }
    if (change.colorVoteHalfLifeMinutes) {
        if (const QString e = validateColorVoteHalfLife(*change.colorVoteHalfLifeMinutes); !e.isEmpty())
            return fail(e);
        next.colorVoteHalfLifeMinutes = *change.colorVoteHalfLifeMinutes;
    }
    // P17 B1
    if (change.colorMode)
        next.colorMode = *change.colorMode;
    if (change.colorCycleMinutes) {
        if (const QString e = validateColorCycle(*change.colorCycleMinutes); !e.isEmpty())
            return fail(e);
        next.colorCycleMinutes = *change.colorCycleMinutes;
    }
    if (change.colorFixedHue) { // P17b-1
        if (const QString e = validateReglerFixedHue(*change.colorFixedHue); !e.isEmpty())
            return fail(e);
        next.colorFixedHue = *change.colorFixedHue;
    }
    for (auto it = change.audioRoutes.constBegin(); it != change.audioRoutes.constEnd(); ++it) {
        if (!next.audioRoutes.contains(it.key()))
            return fail(QStringLiteral("Unbekannter Zweck des Tons «%1».").arg(it.key()));
        if (it.value().isEmpty())
            return fail(QStringLiteral("Keine Einstellung für den Ton «%1» angegeben.").arg(it.key()));
        AudioRoute &route = next.audioRoutes[it.key()];
        if (it.value().output) {
            if (const QString e = validateAudioOutput(*it.value().output); !e.isEmpty())
                return fail(e);
            route.output = *it.value().output;
        }
        if (it.value().offsetMs) {
            if (const QString e = validateAudioOffset(*it.value().offsetMs); !e.isEmpty())
                return fail(e);
            route.offsetMs = *it.value().offsetMs;
        }
    }
    return next;
}

QString CoreSettingsStore::checkChange(const CoreSettingsChange &change) const
{
    QString error;
    applied(change, &error);
    return error;
}

bool CoreSettingsStore::change(const CoreSettingsChange &change, QString *error)
{
    const std::optional<CoreSettings> next = applied(change, error);
    if (!next)
        return false;
    if (*next == m_settings)
        return true;
    if (!write(*next, error))
        return false;
    m_settings = *next;
    return true;
}

bool CoreSettingsStore::resetInvalid(const QDateTime &now, QString *renamedTo, QStringList *log,
                                     QString *error)
{
    if (m_fileError.isEmpty()) {
        *error = QStringLiteral("%1 ist gültig; nichts zurückgesetzt.").arg(m_path);
        return false;
    }
    const QString target = invalidSettingsPath(m_path, now);
    if (QFileInfo::exists(target)) {
        *error = QStringLiteral("%1 gibt es schon; bitte in einer Sekunde noch einmal versuchen.").arg(target);
        return false;
    }
    // Eine nicht lesbare Datei fehlt vielleicht ganz (dann gibt es nichts umzubenennen).
    if (QFileInfo::exists(m_path) && !QFile::rename(m_path, target)) {
        *error = QStringLiteral("%1 kann nicht in %2 umbenannt werden.").arg(m_path, target);
        return false;
    }
    CoreSettings next = m_defaults;
    QStringList warnings;
    fillHomeAddress(&next, log, &warnings);
    log->append(warnings);
    if (!write(next, error)) {
        // Alte Datei zurück, damit der Stand derselbe bleibt.
        QFile::rename(target, m_path);
        return false;
    }
    m_settings = next;
    m_fileError.clear();
    *renamedTo = target;
    log->append(QStringLiteral("Einstellungen: ungültige Datei umbenannt in %1, %2 mit Standardwerten "
                               "neu geschrieben").arg(target, m_path));
    return true;
}

bool CoreSettingsStore::fillMissingHomeAddress(QStringList *log)
{
    if (!m_fileError.isEmpty() || !m_settings.homeAddress.isEmpty())
        return false;
    QString iface;
    QString reason;
    const QString address = m_detector(&iface, &reason);
    if (address.isEmpty())
        return false;
    CoreSettings next = m_settings;
    next.homeAddress = address;
    QString error;
    if (!write(next, &error)) {
        log->append(QStringLiteral("Einstellungen: Adresse im Heimnetz %1 nicht gespeichert: %2")
                        .arg(address, error));
        return false;
    }
    m_settings = next;
    log->append(QStringLiteral("Einstellungen: Adresse im Heimnetz %1 eingetragen (Netzwerkkarte "
                               "%2 der Standardroute, ohne Neustart)").arg(address, iface));
    return true;
}

HomeAddressWatcher::HomeAddressWatcher(CoreSettingsStore *settings, int intervalMs, QObject *parent)
    : QObject(parent)
    , m_settings(settings)
{
    auto *timer = new QTimer(this);
    timer->setInterval(intervalMs);
    connect(timer, &QTimer::timeout, this, &HomeAddressWatcher::check);
    timer->start();
}

bool HomeAddressWatcher::check()
{
    QStringList log;
    const bool filled = m_settings->fillMissingHomeAddress(&log);
    if (filled)
        emit this->filled(log.join(QLatin1Char(' ')));
    else if (!log.isEmpty())
        qWarning("%s", qPrintable(log.join(QLatin1Char(' '))));
    return filled;
}

bool CoreSettingsStore::write(const CoreSettings &settings, QString *error)
{
    const QString dir = QFileInfo(m_path).absolutePath();
    if (!QDir().mkpath(dir)) {
        *error = QStringLiteral("Ordner %1 kann nicht angelegt werden").arg(dir);
        return false;
    }
    // Atomar: vorläufige Datei im selben Ordner, erst commit() benennt um.
    QSaveFile file(m_path);
    const QByteArray data = serializeCoreSettings(settings);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        *error = QStringLiteral("%1 kann nicht geschrieben werden (%2)").arg(m_path, file.errorString());
        return false;
    }
    return true;
}

} // namespace dss
