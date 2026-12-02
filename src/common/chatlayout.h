#pragma once

#include "chatfeed.h"
#include "emotes.h"
#include "sourcegeometry.h"

#include <QList>
#include <QRectF>
#include <QSize>
#include <QString>

#include <functional>
#include <optional>

// P16 A4: Zeilenumbruch einer Chat-Quelle im Kern (Plan 4.1, 4.4; K-04, Nachtrag 2026-11-02: nur
// der Kern bricht um, die Zeichner bekommen fertige Zeilen). Ohne Qt Gui (Regel 9): Breiten der
// Zeichen aus der Schrift selbst (FontWidths, sourcegeometry.h). Alle Lagen in Pixeln des Overlays,
// relativ zur Ecke links oben der Nachricht; x ab dem linken Rand des Kastens.
//
// Aufbau einer Nachricht (Plan 4.1): Kopfzeile mit Symbol der Plattform und Name, darunter die
// Zeilen des Textes mit Einzug unter den Namen, darunter je GIF eine eigene Zeile.

namespace dss {

namespace chatlayout {
inline constexpr double kLineHeightFactor = 1.45;  // Zeilenhöhe = 1,45 × Schriftgrösse (Plan 4.1)
inline constexpr double kMessageGapFactor = 0.75;  // Abstand zwischen Nachrichten (Plan 4.1)
inline constexpr double kIconGapFactor = 0.4;      // Abstand Symbol–Name in Schriftgrössen
inline constexpr double kMissingGlyphEm = 1.2;     // Zeichen ohne Glyphe (Emoji, CJK), Plan 4.4
inline constexpr int kGifLines = 4;                // GIF-Zeile: höchstens 4 Zeilen hoch (Plan 4.1)
// Umbruch bei diesem Anteil der verfügbaren Breite, damit Kerning und Rundung der Zeichner nie
// über den Rand gehen. Gemessen in tst_chatumbruch::qtDeviation (Qt 6.8.2, QFontMetricsF ohne
// Hinting wie der Editor, Be Vietnam Pro Regular und SemiBold, 12 bis 120 px, 2026-12-01): Qt
// zeichnet höchstens 1,06 % breiter als der Kern (Kerning, «WWW…» bei 120 px), meist schmaler
// (bis −4,1 %). 0,97 deckt bis 3,09 %. Chromium (Qt WebEngine 6.8.2, web/chat.js) zeichnet die
// Textstücke des Bildvergleichs «Chat» höchstens 0,01 % breiter (tst_bildvergleich, 2026-12-01).
inline constexpr double kWrapReserve = 0.97;
inline constexpr char16_t kEllipsis = u'…';
// P16 A6: Zeichner. Die Datei youtube-farbig.svg enthält den Schutzraum (viewBox 602,187 ×
// 515,868, das Symbol selbst von y 119,168 bis 396,570); im grösseren Kasten wirkt es so gross wie
// das Twitch-Symbol, ohne die Datei zu ändern (wie im Reiter «Chat-Bot», seit P14).
inline constexpr double kYouTubeBoxFactor = 515.868 / (396.570 - 119.168);
// Schatten auf Text, Namen, Emotes und GIFs (Plan 4.1, Entscheid Lotse 5): Versatz nach unten in
// Pixeln, Unschärfe wie shadowBlur im Canvas (Standardabweichung = Hälfte davon), Schwarz mit
// dieser Deckkraft.
inline constexpr double kShadowOffsetY = 1.0;
inline constexpr double kShadowBlur = 3.0;
inline constexpr double kShadowAlpha = 0.55;
} // namespace chatlayout

// Schrift für den Umbruch: Breiten und Zeilenmasse aus derselben Datei.
struct ChatFont
{
    FontWidths widths;
    FontLineMetrics metrics;

    // false, wenn die Datei keine lesbare Schrift ist
    bool load(const QByteArray &fontFile);
    bool isValid() const { return widths.isValid() && metrics.unitsPerEm > 0; }
};

// Breite eines Textes in Pixeln: Summe der Vorschübe ohne Kerning. Zeichen ohne Glyphe zählen
// kMissingGlyphEm, ausser nicht sichtbare (Kombinationszeichen, Formatzeichen wie ZWJ und
// Variantenwähler): 0.
double chatTextWidth(const FontWidths &font, QStringView text, int pixelSize);

// Grundlinie in einer Zeile der Höhe lineHeight, gemessen ab ihrer Oberkante: Text mittig
// (Oberlänge + Unterlänge wie Qt, fontMetricPixels).
double chatBaseline(const FontLineMetrics &metrics, int pixelSize, double lineHeight);

// Was sich am Umbruch ändert: ändert sich eines davon, rechnet der Kern alle Nachrichten neu
// (Plan 4.4). Die Schriften gehören dazu (Verweise in ChatProperties).
struct ChatLayoutParams
{
    int boxWidth = 0;       // Kasten der Quelle, ganze Pixel (Regel 11)
    int boxHeight = 0;
    int fontSize = 26;
    int maxMessages = 0;    // 0 = so viele wie passen
    bool platformIcon = true;
    double reserve = chatlayout::kWrapReserve;
    ChatNewestAt newestAt = ChatNewestAt::Bottom; // P17 C1: wo die neueste im Kasten liegt

    double lineHeight() const { return fontSize * chatlayout::kLineHeightFactor; }
    double gap() const { return fontSize * chatlayout::kMessageGapFactor; }
    bool operator==(const ChatLayoutParams &) const = default;
};

// Ein Stück einer Zeile: Text (Wörter mit den Leerzeichen dazwischen) oder ein Emote.
struct ChatLayoutRun
{
    QString text;                // Text; beim Emote sein Name (Ersatz ohne Bild)
    std::optional<Emote> emote;
    double x = 0;
    double width = 0;
    double height = 0;           // nur Emote: Höhe des Bildes, senkrecht mittig in der Zeile
    bool overlay = false;        // Zero-Width-Emote über dem vorigen Emote, verschiebt nichts

    bool operator==(const ChatLayoutRun &) const = default;
};

struct ChatLayoutLine
{
    double y = 0;                // Oberkante der Zeile
    double width = 0;            // rechter Rand des letzten Stücks minus Einzug
    QList<ChatLayoutRun> runs;

    bool operator==(const ChatLayoutLine &) const = default;
};

struct ChatLayoutGif
{
    ChatGif gif;
    double x = 0;
    double y = 0;                // Oberkante der GIF-Zeile
    double width = 0;            // Bild: width × height, oben bündig in der Zeile
    double height = 0;

    bool operator==(const ChatLayoutGif &) const = default;
};

struct ChatMessageLayout
{
    bool icon = false;           // Symbol der Plattform zeigen
    double iconSize = 0;         // quadratischer Platz links in der Kopfzeile
    QString name;                // Name, wenn nötig mit «…» gekürzt
    double nameX = 0;
    double nameWidth = 0;
    double indent = 0;           // Einzug der Textzeilen und GIFs (= nameX)
    double lineHeight = 0;
    double nameBaseline = 0;     // Grundlinien ab Oberkante der jeweiligen Zeile
    double textBaseline = 0;
    QList<ChatLayoutLine> lines; // Textzeilen unter der Kopfzeile
    QList<ChatLayoutGif> gifs;
    double height = 0;           // ganze Nachricht

    bool operator==(const ChatMessageLayout &) const = default;
};

// Grösse eines geladenen GIFs in Pixeln. Leer: nicht (noch nicht) geladen, dann bekommt das GIF
// keine Zeile (P16 N1: keine leere Lücke). Ohne Funktion: jedes GIF quadratisch.
using ChatImageSize = std::function<QSize(const QString &url)>;
// Hat der Zeichner das Bild des Emotes? false: das Emote steht als sein Wort im Text (P16 N1).
// Ohne Funktion: jedes Emote als Bild.
using ChatEmoteReady = std::function<bool(const Emote &emote)>;

// Bricht eine Nachricht um. Abschnitte aus chatSegments(message.fragments, index); ohne Fragmente
// gilt message.text als Text. Umbruch an Leerzeichen bei reserve × (Kastenbreite − Einzug); ein
// Wort, das allein breiter ist, wird an der Grenze der Schriftzeichen (Grapheme) geteilt. Emotes
// sind unteilbar, so hoch wie die Zeile, Breite nach Seitenverhältnis (unbekannt: quadratisch);
// ist eines breiter als die Zeile, wird es verkleinert. Leerzeichen am Zeilenanfang und -ende
// fallen weg. iconShown: Symbol vorhanden und gewünscht (platformIcon und Datei da).
ChatMessageLayout layoutChatMessage(const ChatFeedMessage &message, const EmoteIndex &index,
                                    const ChatFont &textFont, const ChatFont &nameFont,
                                    const ChatLayoutParams &params, bool iconShown,
                                    const ChatImageSize &gifSize = {}, const ChatEmoteReady &emoteReady = {});

// Welche Nachrichten in den Kasten passen (Plan 4.1): die neueste unten bündig, ältere darüber mit
// Abstand gap(). Bei newestAt Top (P17 C1, Plan 4.) die neueste oben bündig (top 0), ältere darunter
// mit demselben Abstand. Nur ganz passende; maxMessages > 0 begrenzt zusätzlich. heights und tops:
// älteste zuerst, in beiden Richtungen.
struct ChatBoxLayout
{
    int first = 0;               // erste sichtbare Nachricht (Stelle in heights)
    QList<double> tops;          // Oberkante je sichtbarer Nachricht ab first, im Kasten

    int count() const { return int(tops.size()); }
    bool operator==(const ChatBoxLayout &) const = default;
};
ChatBoxLayout chatBoxLayout(const QList<double> &heights, const ChatLayoutParams &params);

// --- P16 A6: was beide Zeichner gleich rechnen (gleiche Formeln in web/chat.js, K-06) ---

// Lage des Symbols in der Kopfzeile, relativ zur Ecke der Nachricht: die Datei (Grösse fileSize,
// Seitenverhältnis bleibt) passt in ein Quadrat iconSize × Faktor (YouTube kYouTubeBoxFactor, sonst
// 1), mittig auf dem Platz iconSize × iconSize. Leer bei ungültigen Grössen.
QRectF chatIconRect(double iconSize, const QSizeF &fileSize, bool youtube);

// Versatz nach unten beim Nachrücken, für alle Nachrichten einer Quelle gleich: Die neueste kommt
// von unten herein, die älteren rücken mit ihr um ihre Höhe plus Abstand nach oben
// ((1 − chatRiseProgress) × (Höhe der neuesten + Abstand)). newestAgeMs: Alter der neuesten.
// Bei newestAt Top (P17 C2, Plan 4.) gespiegelt mit Vorzeichen −1: Die neueste kommt von oben
// herein, die älteren rücken nach unten.
double chatRiseOffset(qint64 newestAgeMs, double newestHeight, int fontSize,
                      ChatNewestAt newestAt = ChatNewestAt::Bottom);

} // namespace dss
