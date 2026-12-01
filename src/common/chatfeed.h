#pragma once

#include "chatbotlive.h"
#include "emotes.h"
#include "event.h"
#include "overlay.h"

#include <QList>
#include <QString>

#include <functional>

// P16 A2: Nachrichten einer Chat-Quelle im Kern (Plan 4.2, 4.3), ohne Qt Gui (Regel 9). Nimmt
// Ereignisse vom Fluss, filtert nach Plattform, hält höchstens kMaxMessages, entfernt Gelöschtes
// sofort und rechnet die Namensfarbe und die Zeiten für Einblenden und Ausblenden. Zeilenumbruch
// (A4) und Bilder (A3) kommen später; die Nachrichten sind Laufdaten und werden nie gespeichert.

namespace dss {

namespace chatfeed {
inline constexpr int kMaxMessages = 50;       // je Chat-Quelle (Plan 4.2)
inline constexpr int kFadeInMs = 250;         // Einblenden und Nachrücken (Plan 4.1)
inline constexpr int kFadeOutMs = 1000;       // Ausblenden nach fade_after_s (Plan 4.1)
inline constexpr double kMinNameLightness = 0.62; // OKLab L, darunter hebt der Kern an (Plan 4.3)
// Marke des Probelaufs in data (Plan 4.6). Der Feed zeigt solche Nachrichten wie echte und führt
// die Marke nur mit; gesetzt wird sie mit --vorfuehrung (A9).
inline constexpr char kDemoField[] = "demo";
} // namespace chatfeed

// Eine Nachricht, wie sie die Zeichner bekommen. nameColor ist fertig (#RRGGBB, angehoben).
// fragments: bei Twitch aus EventSub, bei YouTube ein Fragment text mit dem ganzen Text.
// arrivedMs: Uhr des Aufrufers (ms) beim Eintreffen, Grundlage aller Zeiten.
struct ChatFeedMessage
{
    QString messageId;
    ChatPlatform platform = ChatPlatform::None;
    QString userId;
    QString userName;
    QString nameColor;
    QString text;
    QList<ChatFragment> fragments;
    bool demo = false;
    qint64 arrivedMs = 0;

    bool operator==(const ChatFeedMessage &) const = default;
};

// --- Namensfarbe (Plan 4.3) ---

// 15 Standardfarben von Twitch für Zuschauer ohne eigene Farbe (#RRGGBB).
const QList<QString> &chatDefaultNameColors();
// Fester Eintrag aus chatDefaultNameColors() für eine Kennung (Twitch-Benutzer-ID oder
// YouTube-Kanal-ID); gleiche Kennung, gleiche Farbe, auch über Neustarts.
QString chatDefaultNameColor(const QString &userId);
// Helligkeit L in OKLab (0 bis 1) einer Farbe #RRGGBB bzw. #RRGGBBAA; -1 bei ungültiger Farbe.
double oklabLightness(const QString &color);
// Hebt L auf mindestens minLightness an; Farbton bleibt, die Buntheit sinkt nur so weit, dass die
// Farbe in sRGB darstellbar bleibt. Ergebnis #RRGGBB (Alpha fällt weg); ungültig → leer.
QString liftLightness(const QString &color, double minLightness = chatfeed::kMinNameLightness);
// Farbe, die die Zeichner bekommen: eigene Farbe, sonst Standardfarbe, dann angehoben.
QString chatNameColor(const QString &eventColor, const QString &userId);

// --- Zeiten (Plan 4.1) ---

// Ease-out (kubisch) für t in 0 bis 1; dieselbe Formel kommt in web/chat.js (K-06).
double chatEaseOut(double t);
// Deckkraft 0 bis 1: Einblenden über kFadeInMs, nach fadeAfterS Ausblenden über kFadeOutMs
// (fadeAfterS 0 = nie).
double chatMessageOpacity(qint64 arrivedMs, qint64 nowMs, int fadeAfterS);
// Fortschritt 0 bis 1 des Nachrückens der älteren Nachrichten nach der neuesten (ease-out).
// Der Versatz nach oben ist (1 − Fortschritt) × Höhe der neuesten Nachricht.
double chatRiseProgress(qint64 newestArrivedMs, qint64 nowMs);

// Liste einer Chat-Quelle, älteste zuerst.
class ChatFeed
{
public:
    // Plattform, Höchstzahl und Ausblendzeit der Quelle. Passt eine Nachricht nicht mehr zur
    // Plattform oder zur Höchstzahl, fällt sie weg; true, wenn sich die Liste geändert hat.
    bool setProperties(const ChatProperties &properties);

    // Ein Ereignis vom Fluss: neue Nachricht (twitch.chat_message, twitch.first_message,
    // youtube.chat_message) oder Moderation (twitch.chat_message_deleted, twitch.chat_user_cleared,
    // twitch.chat_cleared, youtube.message_deleted, youtube.user_banned). Andere Typen und
    // Nachrichten einer anderen Plattform übergeht er. Eine message_id steht nur einmal (die erste
    // Nachricht kommt auch als twitch.first_message). true, wenn sich die Liste geändert hat.
    bool add(const events::Event &event, qint64 nowMs);

    // Entfernt Nachrichten, deren Ausblenden vorbei ist; true, wenn eine wegfiel.
    bool removeExpired(qint64 nowMs);
    // Nächster Zeitpunkt (ms), an dem sich Deckkraft oder Lage ändern oder eine Nachricht wegfällt;
    // -1, wenn nichts ansteht. Danach richtet der Kern seinen Takt.
    qint64 nextChangeMs(qint64 nowMs) const;

    void clear() { m_messages.clear(); }
    const QList<ChatFeedMessage> &messages() const { return m_messages; }
    const ChatProperties &properties() const { return m_properties; }

private:
    bool accepts(ChatPlatform platform) const;
    int limit() const;
    bool trim();
    bool removeIf(const std::function<bool(const ChatFeedMessage &)> &match);

    ChatProperties m_properties;
    QList<ChatFeedMessage> m_messages;
};

} // namespace dss
