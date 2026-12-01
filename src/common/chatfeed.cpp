#include "chatfeed.h"

#include <QJsonObject>

#include <algorithm>
#include <cmath>

namespace dss {

namespace {

struct Rgb
{
    double r = 0, g = 0, b = 0; // sRGB, 0 bis 1
};

struct Lab
{
    double l = 0, a = 0, b = 0;
};

// #RRGGBB oder #RRGGBBAA; Alpha fällt weg
bool parseColor(const QString &color, Rgb *rgb)
{
    if (!color.startsWith(QLatin1Char('#')) || (color.size() != 7 && color.size() != 9))
        return false;
    bool ok = true;
    const uint value = QStringView(color).mid(1, 6).toUInt(&ok, 16);
    if (!ok)
        return false;
    if (color.size() == 9) {
        (void)QStringView(color).mid(7, 2).toUInt(&ok, 16);
        if (!ok)
            return false;
    }
    rgb->r = ((value >> 16) & 0xFF) / 255.0;
    rgb->g = ((value >> 8) & 0xFF) / 255.0;
    rgb->b = (value & 0xFF) / 255.0;
    return true;
}

QString colorName(const Rgb &rgb)
{
    const auto byte = [](double c) { return int(std::lround(std::clamp(c, 0.0, 1.0) * 255.0)); };
    return QStringLiteral("#%1%2%3")
        .arg(byte(rgb.r), 2, 16, QLatin1Char('0'))
        .arg(byte(rgb.g), 2, 16, QLatin1Char('0'))
        .arg(byte(rgb.b), 2, 16, QLatin1Char('0'))
        .toUpper();
}

// sRGB ↔ linear (CSS Color 4, https://www.w3.org/TR/css-color-4/)
double toLinear(double c)
{
    return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

double toGamma(double c)
{
    return c <= 0.0031308 ? 12.92 * c : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055;
}

// OKLab nach https://bottosson.github.io/posts/oklab/ (Matrizen wie dort und in CSS Color 4)
Lab linearToOklab(double r, double g, double b)
{
    const double l = std::cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const double m = std::cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const double s = std::cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    return {0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
            1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
            0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s};
}

// Ergebnis linear, kann ausserhalb 0 bis 1 liegen (nicht darstellbar)
Rgb oklabToLinear(const Lab &lab)
{
    const double l = std::pow(lab.l + 0.3963377774 * lab.a + 0.2158037573 * lab.b, 3);
    const double m = std::pow(lab.l - 0.1055613458 * lab.a - 0.0638541728 * lab.b, 3);
    const double s = std::pow(lab.l - 0.0894841775 * lab.a - 1.2914855480 * lab.b, 3);
    return {+4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s,
            -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
            -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s};
}

Lab toOklab(const Rgb &rgb)
{
    return linearToOklab(toLinear(rgb.r), toLinear(rgb.g), toLinear(rgb.b));
}

bool inGamut(const Rgb &linear)
{
    constexpr double kEps = 1e-6;
    return linear.r >= -kEps && linear.r <= 1 + kEps && linear.g >= -kEps && linear.g <= 1 + kEps
           && linear.b >= -kEps && linear.b <= 1 + kEps;
}

// L fest, Farbton fest; die Buntheit sinkt per Binärsuche, bis die Farbe in sRGB liegt (wie das
// Gamut-Mapping von CSS Color 4, ohne dessen JND-Abkürzung)
Rgb withLightness(const Lab &lab, double lightness)
{
    Lab target{lightness, lab.a, lab.b};
    Rgb linear = oklabToLinear(target);
    if (!inGamut(linear)) {
        double low = 0, high = 1;
        for (int i = 0; i < 40; ++i) {
            const double mid = (low + high) / 2;
            if (inGamut(oklabToLinear({lightness, lab.a * mid, lab.b * mid})))
                low = mid;
            else
                high = mid;
        }
        linear = oklabToLinear({lightness, lab.a * low, lab.b * low});
    }
    return {toGamma(std::clamp(linear.r, 0.0, 1.0)), toGamma(std::clamp(linear.g, 0.0, 1.0)),
            toGamma(std::clamp(linear.b, 0.0, 1.0))};
}

ChatPlatform platformOf(const QString &type)
{
    if (type.startsWith(QLatin1String("twitch.")))
        return ChatPlatform::Twitch;
    if (type.startsWith(QLatin1String("youtube.")))
        return ChatPlatform::YouTube;
    return ChatPlatform::None;
}

qint64 fadeOutStart(const ChatFeedMessage &message, int fadeAfterS)
{
    return message.arrivedMs + qint64(fadeAfterS) * 1000;
}

} // namespace

// Standardfarben des Twitch-Chats für Zuschauer ohne gewählte Farbe. [OFFEN] Ohne Netz nicht gegen
// eine Quelle geprüft (Plan 4.3, Regel 4): Liste aus dem Wissen über den Webchat von Twitch und
// tmi.js; die Reihenfolge ist für die Zuordnung ohne Bedeutung.
const QList<QString> &chatDefaultNameColors()
{
    static const QList<QString> colors = {
        QStringLiteral("#FF0000"), QStringLiteral("#0000FF"), QStringLiteral("#008000"),
        QStringLiteral("#B22222"), QStringLiteral("#FF7F50"), QStringLiteral("#9ACD32"),
        QStringLiteral("#FF4500"), QStringLiteral("#2E8B57"), QStringLiteral("#DAA520"),
        QStringLiteral("#D2691E"), QStringLiteral("#5F9EA0"), QStringLiteral("#1E90FF"),
        QStringLiteral("#FF69B4"), QStringLiteral("#8A2BE2"), QStringLiteral("#00FF7F"),
    };
    return colors;
}

QString chatDefaultNameColor(const QString &userId)
{
    // FNV-1a über UTF-8: fest über Neustarts (qHash hat einen Zufallswert je Prozess)
    quint32 hash = 2166136261u;
    for (const char c : userId.toUtf8()) {
        hash ^= quint8(c);
        hash *= 16777619u;
    }
    const QList<QString> &colors = chatDefaultNameColors();
    return colors.at(int(hash % quint32(colors.size())));
}

double oklabLightness(const QString &color)
{
    Rgb rgb;
    if (!parseColor(color, &rgb))
        return -1;
    return toOklab(rgb).l;
}

QString liftLightness(const QString &color, double minLightness)
{
    Rgb rgb;
    if (!parseColor(color, &rgb))
        return {};
    const Lab lab = toOklab(rgb);
    if (lab.l >= minLightness)
        return colorName(rgb);
    // Runden auf 8 Bit kann L knapp unter die Grenze drücken: dann etwas höher zielen
    QString result;
    for (double target = minLightness; target <= 1.0; target += 0.001) {
        result = colorName(withLightness(lab, target));
        if (oklabLightness(result) >= minLightness)
            break;
    }
    return result;
}

QString chatNameColor(const QString &eventColor, const QString &userId)
{
    const QString lifted = liftLightness(eventColor);
    return lifted.isEmpty() ? liftLightness(chatDefaultNameColor(userId)) : lifted;
}

double chatEaseOut(double t)
{
    const double u = 1 - std::clamp(t, 0.0, 1.0);
    return 1 - u * u * u;
}

double chatMessageOpacity(qint64 arrivedMs, qint64 nowMs, int fadeAfterS)
{
    const double in = std::clamp(double(nowMs - arrivedMs) / chatfeed::kFadeInMs, 0.0, 1.0);
    if (fadeAfterS <= 0)
        return in;
    const qint64 start = arrivedMs + qint64(fadeAfterS) * 1000;
    const double out = std::clamp(1 - double(nowMs - start) / chatfeed::kFadeOutMs, 0.0, 1.0);
    return std::min(in, out);
}

double chatRiseProgress(qint64 newestArrivedMs, qint64 nowMs)
{
    return chatEaseOut(double(nowMs - newestArrivedMs) / chatfeed::kFadeInMs);
}

bool ChatFeed::setProperties(const ChatProperties &properties)
{
    m_properties = properties;
    const bool removed = removeIf([this](const ChatFeedMessage &m) { return !accepts(m.platform); });
    return trim() || removed;
}

bool ChatFeed::add(const events::Event &event, qint64 nowMs)
{
    const QString &type = event.type;
    const QJsonObject &data = event.data;
    const ChatPlatform platform = platformOf(type);
    const QString messageId = data.value(QLatin1String("message_id")).toString();
    const QString userId = data.value(QLatin1String("user_id")).toString();

    // Moderation: sofort entfernen, ohne Ausblenden (Entscheid Lotse 8)
    if (type == QLatin1String("twitch.chat_message_deleted") || type == QLatin1String("youtube.message_deleted"))
        return !messageId.isEmpty() && removeIf([&](const ChatFeedMessage &m) {
                   return m.platform == platform && m.messageId == messageId;
               });
    if (type == QLatin1String("twitch.chat_user_cleared") || type == QLatin1String("youtube.user_banned"))
        return !userId.isEmpty() && removeIf([&](const ChatFeedMessage &m) {
                   return m.platform == platform && m.userId == userId;
               });
    if (type == QLatin1String("twitch.chat_cleared"))
        return removeIf([&](const ChatFeedMessage &m) { return m.platform == platform; });

    // Nachrichten des Bots werden gezeigt (Entscheid Lotse 7); twitch.chat_sent nicht, das Echo
    // kommt als twitch.chat_message
    if (type != QLatin1String("twitch.chat_message") && type != QLatin1String("twitch.first_message")
        && type != QLatin1String("youtube.chat_message"))
        return false;
    if (!accepts(platform))
        return false;
    if (!messageId.isEmpty()
        && std::any_of(m_messages.cbegin(), m_messages.cend(), [&](const ChatFeedMessage &m) {
               return m.platform == platform && m.messageId == messageId;
           }))
        return false;

    ChatFeedMessage message;
    message.messageId = messageId;
    message.platform = platform;
    message.userId = userId;
    message.userName = data.value(QLatin1String("user_name")).toString();
    if (message.userName.isEmpty())
        message.userName = data.value(QLatin1String("user_login")).toString();
    message.text = data.value(QLatin1String("text")).toString();
    if (platform == ChatPlatform::Twitch)
        message.fragments = chatFragments(data.value(QLatin1String("fragments")));
    if (message.fragments.isEmpty() && !message.text.isEmpty())
        message.fragments = {ChatFragment{QStringLiteral("text"), message.text, {}, {}, {}, {}}};
    const QString color = platform == ChatPlatform::Twitch ? data.value(QLatin1String("color")).toString() : QString();
    message.nameColor = chatNameColor(color, userId);
    message.demo = data.value(QLatin1String(chatfeed::kDemoField)).toBool();
    message.arrivedMs = nowMs;
    m_messages.append(message);
    trim();
    return true;
}

bool ChatFeed::removeExpired(qint64 nowMs)
{
    const int fadeAfterS = m_properties.fadeAfterS;
    if (fadeAfterS <= 0)
        return false;
    return removeIf([&](const ChatFeedMessage &m) {
        return nowMs >= fadeOutStart(m, fadeAfterS) + chatfeed::kFadeOutMs;
    });
}

qint64 ChatFeed::nextChangeMs(qint64 nowMs) const
{
    const int fadeAfterS = m_properties.fadeAfterS;
    qint64 next = -1;
    for (const ChatFeedMessage &m : m_messages) {
        // Einblenden und Nachrücken laufen, oder Ausblenden läuft: jetzt
        if (nowMs < m.arrivedMs + chatfeed::kFadeInMs)
            return nowMs;
        if (fadeAfterS <= 0)
            continue;
        const qint64 start = fadeOutStart(m, fadeAfterS);
        if (nowMs >= start)
            return nowMs;
        if (next < 0 || start < next)
            next = start;
    }
    return next;
}

bool ChatFeed::accepts(ChatPlatform platform) const
{
    switch (m_properties.platforms) {
    case ChatPlatforms::Twitch:
        return platform == ChatPlatform::Twitch;
    case ChatPlatforms::YouTube:
        return platform == ChatPlatform::YouTube;
    case ChatPlatforms::Both:
        return platform == ChatPlatform::Twitch || platform == ChatPlatform::YouTube;
    }
    return false;
}

int ChatFeed::limit() const
{
    const int max = m_properties.maxMessages;
    return max > 0 ? std::min(max, chatfeed::kMaxMessages) : chatfeed::kMaxMessages;
}

// Älteste fallen weg, bis die Höchstzahl stimmt
bool ChatFeed::trim()
{
    const qsizetype excess = m_messages.size() - limit();
    if (excess <= 0)
        return false;
    m_messages.remove(0, excess);
    return true;
}

bool ChatFeed::removeIf(const std::function<bool(const ChatFeedMessage &)> &match)
{
    return m_messages.removeIf(match) > 0;
}

} // namespace dss
