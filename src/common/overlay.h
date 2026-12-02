#pragma once

#include <QHash>
#include <QList>
#include <QRect>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QUuid>

#include <optional>

// Datenmodell eines Overlays (P04, K-01). Nur Qt Core.
// Alle Lagen und Grössen sind ganze Pixel der Overlay-Auflösung (CLAUDE.md Regel 11).
// Ungültige Werte werden mit einer Meldung abgewiesen, nie still korrigiert.
// Beschreibung des Dateiformats: docs/06-overlay-format.md

namespace dss {

// Grenzen der Werte, siehe docs/06-overlay-format.md
inline constexpr int kOverlayMinSize = 1;
inline constexpr int kOverlayMaxWidth = 7680;
inline constexpr int kOverlayMaxHeight = 4320;
inline constexpr int kSourceMinSize = 1;
inline constexpr int kRotationMin = 0;    // Zehntelgrad
inline constexpr int kRotationMax = 3599; // Zehntelgrad, also 359.9 °
inline constexpr int kFontWeightMin = 100;
inline constexpr int kFontWeightMax = 900;
inline constexpr int kFontSizeMin = 1;
inline constexpr int kVolumeMin = 0;   // Prozent
inline constexpr int kVolumeMax = 100; // Prozent
// Art "chat" (P16, Plan Abschnitt 2)
inline constexpr int kChatFontSizeMin = 8;
inline constexpr int kChatFontSizeMax = 200;
inline constexpr int kChatMaxMessagesMax = 50; // 0 = so viele, wie in den Kasten passen
inline constexpr int kChatFadeAfterMax = 3600; // Sekunden, 0 = nie ausblenden
// Art "background" (P16, Plan Abschnitt 2)
inline constexpr int kHueMax = 359;
inline constexpr int kSaturationMax = 200; // Prozent
inline constexpr int kGlowMax = 100;       // Prozent
inline constexpr int kBarHeightMin = 4;
inline constexpr int kBarHeightMax = 100;
// Art "color_area" (P17, Plan Abschnitt 2)
inline constexpr int kColorAreaBorderMin = 1;
inline constexpr int kColorAreaBorderMax = 500;
inline constexpr int kColorAreaRadiusMax = 2000;
// Kasten beim Hinzufügen (P17, Entscheid Lotse 9): innen 640 x 360 bei Rand 12
inline constexpr int kColorAreaDefaultWidth = 664;
inline constexpr int kColorAreaDefaultHeight = 384;

enum class SourceKind { Text, Image, Video, Chat, Background, ColorArea };
enum class TextAlign { Left, Center, Right };
enum class ChatPlatforms { Twitch, YouTube, Both };
enum class HueMode { Vote, Fixed };
enum class ChatNewestAt { Bottom, Top };
enum class ColorAreaShape { Frame, Fill };

// Namen wie in der Datei: "text", "image", "video", "chat", "background", "color_area" bzw.
// "left", "center", "right" bzw. "twitch", "youtube", "both" bzw. "vote", "fixed" bzw. "bottom",
// "top" bzw. "frame", "fill"
QString sourceKindName(SourceKind kind);
bool sourceKindFromName(const QString &name, SourceKind *kind);
QString textAlignName(TextAlign align);
bool textAlignFromName(const QString &name, TextAlign *align);
QString chatPlatformsName(ChatPlatforms platforms);
bool chatPlatformsFromName(const QString &name, ChatPlatforms *platforms);
QString hueModeName(HueMode mode);
bool hueModeFromName(const QString &name, HueMode *mode);
QString chatNewestAtName(ChatNewestAt newestAt);
bool chatNewestAtFromName(const QString &name, ChatNewestAt *newestAt);
QString colorAreaShapeName(ColorAreaShape shape);
bool colorAreaShapeFromName(const QString &name, ColorAreaShape *shape);

// Eigenschaften der Art "text" (TX-01 bis TX-05)
struct TextProperties
{
    QString content;                           // mehrzeilig, Zeilenwechsel als '\n'
    QString fontFile;                          // Verweis "media/<sha256>.<endung>"
    int weight = 400;                          // 100 bis 900
    bool italic = false;
    int fontSize = 48;                         // Pixel
    QString color = QStringLiteral("#FFFFFFFF"); // #RRGGBBAA
    TextAlign align = TextAlign::Left;

    bool operator==(const TextProperties &) const = default;
};

// Eigenschaften der Art "chat" (P16, Plan Abschnitt 2). Die Werte sind die Standardwerte beim
// Hinzufügen; die Schriften setzt, wer die Quelle anlegt (Be Vietnam Pro in media/).
// Nachrichten sind Laufdaten und stehen nie in der Overlay-Datei.
struct ChatProperties
{
    ChatPlatforms platforms = ChatPlatforms::Both;
    QString fontFile;     // Text der Nachricht, Verweis "media/<sha256>.<endung>"
    QString nameFontFile; // Name, Verweis "media/<sha256>.<endung>"
    int fontSize = 26;    // Pixel, 8 bis 200
    int maxMessages = 0;  // 0 bis 50, 0 = so viele, wie in den Kasten passen
    int fadeAfterS = 60;  // Sekunden, 0 bis 3600, 0 = nie
    QString textColor = QStringLiteral("#F4F4F5FF"); // #RRGGBBAA
    bool shadow = true;
    bool platformIcon = true;
    // Wo neue Nachrichten erscheinen (P17): unten (ältere wandern nach oben, wie bis Format 6)
    // oder oben (ältere wandern nach unten). Format 6 und älter: unten.
    ChatNewestAt newestAt = ChatNewestAt::Bottom;

    bool operator==(const ChatProperties &) const = default;
};

// Eigenschaften der Art "background" (P16, Plan Abschnitt 2). Die Bilder stehen nicht im Format.
struct BackgroundProperties
{
    HueMode hueMode = HueMode::Vote;
    int hue = 195;        // Farbton 0 bis 359; bei Vote der Farbton, solange es keine Stimme gibt
    int saturation = 50;  // Prozent, 0 bis 200 (0 = Originalbild)
    int glow = 20;        // Prozent, 0 bis 100
    bool bar = true;      // Farbleiste mit Regler zeigen
    int barHeight = 12;   // Pixel, 4 bis 100

    bool operator==(const BackgroundProperties &) const = default;
};

// Eigenschaften der Art "color_area" (P17, Plan Abschnitt 2). Die Werte sind die Standardwerte
// beim Hinzufügen. Keine Farbe im Format: Die Farbe kommt immer vom Regler.
struct ColorAreaProperties
{
    ColorAreaShape shape = ColorAreaShape::Frame; // Rahmen (innen durchsichtig) oder volle Fläche
    int border = 12;  // Randbreite in Pixeln, 1 bis 500; nur bei Frame wirksam, bleibt bei Fill
    int radius = 16;  // Radius der äusseren Ecke in Pixeln, 0 bis 2000; wirksam höchstens die
                      // halbe kürzere Seite
    bool glow = false; // Glow mit Lichtlauf

    bool operator==(const ColorAreaProperties &) const = default;
};

struct Source
{
    QUuid id;
    SourceKind kind = SourceKind::Image;
    QString name;
    int x = 0;
    int y = 0;
    int width = 1;
    int height = 1;
    int rotation = 0; // Zehntelgrad um die Mitte der Quelle
    // Gespiegelt (P09b, Entscheid 4): Der Inhalt wird im Kasten gespiegelt, an der senkrechten
    // (waagrecht gespiegelt) bzw. waagrechten Mittellinie (senkrecht gespiegelt) des ungedrehten
    // Kastens, danach gedreht. Breite und Höhe bleiben positiv, der Kasten bleibt, wo er ist.
    bool flipHorizontal = false;
    bool flipVertical = false;
    bool visible = true;
    TextProperties text; // nur bei SourceKind::Text
    ChatProperties chat;             // nur bei SourceKind::Chat (P16)
    BackgroundProperties background; // nur bei SourceKind::Background (P16)
    ColorAreaProperties colorArea;   // nur bei SourceKind::ColorArea (P17)
    QString file;       // nur bei Image und Video: Verweis "media/<sha256>.<endung>"
    bool loop = false;   // nur bei Video: am Ende wieder von vorne, Standard nicht wiederholen
    // Nur bei Video (P09, Entscheid 9): am Ende das letzte Bild stehen lassen. Ohne beides wird
    // die Quelle am Ende leer (durchsichtig). Mit loop hat holdAtEnd keine Wirkung.
    bool holdAtEnd = false;
    // Nur bei Video (P12b, Antwort 3 des Nutzers): Lautstärke des Tons in Prozent (0 bis 100) und
    // stumm. Den Ton spielt nur der Kern, die Browserquelle bleibt stumm. Neue Quellen: 100, nicht
    // stumm.
    int volume = 100;
    bool muted = false;

    bool operator==(const Source &) const = default;
};

struct Overlay
{
    QUuid id;
    QString name;
    QString address;
    int width = 1920;
    int height = 1080;
    QList<Source> sources; // Zeichenreihenfolge: das erste Element liegt hinten
    // Ausgabe ein/aus (E-24, P10): aus = die Browserquelle zeigt nichts (leer, durchsichtig), der
    // Editor zeigt und bearbeitet das Overlay weiter. Neue Overlays: ein.
    bool output = true;

    bool operator==(const Overlay &) const = default;
};

// Prüfungen: leerer String = gültig, sonst eine Meldung auf Deutsch.
QString validateOverlayName(const QString &name);
QString validateOverlaySize(int width, int height);
QString validateAddress(const QString &address);
QString validateSourceGeometry(int width, int height, int rotation);
QString validateMediaReference(const QString &reference);
QString validateColor(const QString &color);
QString validateTextProperties(const TextProperties &text);
QString validateChatProperties(const ChatProperties &chat);
QString validateBackgroundProperties(const BackgroundProperties &background);
QString validateColorAreaProperties(const ColorAreaProperties &colorArea);
QString validateSource(const Source &source);
// Prüft das ganze Overlay einschliesslich aller Quellen und eindeutiger Kennungen.
QString validateOverlay(const Overlay &overlay);

// Auflösung eines bestehenden Overlays ändern (P09, Entscheid 5). Die Quellen behalten ihre
// Pixelwerte; was danach ausserhalb liegt, ist teilweise ausserhalb der Leinwand.
QString setOverlaySize(Overlay *overlay, int width, int height);

// Bearbeiten der Quellen eines Overlays (E-07, Datenteil von E-08).
// Bei einem Fehler bleibt das Overlay unverändert und die Meldung wird zurückgegeben.
int sourceIndex(const Overlay &overlay, const QUuid &sourceId); // -1, wenn nicht vorhanden
QString addSource(Overlay *overlay, const Source &source);
QString removeSource(Overlay *overlay, const QUuid &sourceId);
QString moveSourceForward(Overlay *overlay, const QUuid &sourceId);  // eine Stufe nach vorne
QString moveSourceBackward(Overlay *overlay, const QUuid &sourceId); // eine Stufe nach hinten
QString setSourceVisible(Overlay *overlay, const QUuid &sourceId, bool visible);
QString setSourceGeometry(Overlay *overlay, const QUuid &sourceId, int x, int y, int width,
                          int height, int rotation);
// Setzt die Quelle an die Stelle index der Zeichenreihenfolge (0 = ganz hinten), P08.
QString moveSource(Overlay *overlay, const QUuid &sourceId, int index);

// Änderung einzelner Eigenschaften einer Quelle (P08, Teil E). Nur gesetzte Werte ändern sich.
// Schriftdatei, Gewicht und kursiv ändern sich nur zusammen (OverlayStore::setTextFont), die
// Datei von Bild und Video nur mit einer Kopie im Datenordner.
struct SourceChanges
{
    std::optional<QString> name;
    std::optional<int> x;
    std::optional<int> y;
    std::optional<int> width;
    std::optional<int> height;
    std::optional<int> rotation; // Zehntelgrad
    std::optional<bool> flipHorizontal; // P09b
    std::optional<bool> flipVertical;   // P09b
    std::optional<bool> visible;
    std::optional<bool> loop;        // nur Video
    std::optional<bool> holdAtEnd;   // nur Video (P09)
    std::optional<int> volume;       // nur Video (P12b), Prozent
    std::optional<bool> muted;       // nur Video (P12b)
    std::optional<QString> content;  // nur Text
    std::optional<int> fontSize;     // nur Text
    std::optional<QString> color;    // nur Text, #RRGGBBAA
    std::optional<TextAlign> align;  // nur Text
    // P16 A8: nur Chat (Dock «Eigenschaften», Bereich «Chat»); die Schriften ändern sich nicht
    std::optional<ChatPlatforms> chatPlatforms;
    std::optional<int> chatFontSize;
    std::optional<int> chatMaxMessages;
    std::optional<int> chatFadeAfterS;
    std::optional<QString> chatTextColor; // #RRGGBBAA
    std::optional<bool> chatShadow;
    std::optional<bool> chatPlatformIcon;
    // P16 B7: nur Hintergrund (Plan P16, Abschnitt 2), Grenzen wie in BackgroundProperties
    std::optional<HueMode> hueMode;
    std::optional<int> hue;
    std::optional<int> saturation;
    std::optional<int> glow;
    std::optional<bool> bar;
    std::optional<int> barHeight;
    // P17 G2 (Schnittstelle 23): Laufrichtung des Chats und Felder der Farbfläche (Plan P17,
    // Abschnitt 2), Grenzen wie in ChatProperties und ColorAreaProperties
    std::optional<ChatNewestAt> chatNewestAt;
    std::optional<ColorAreaShape> colorAreaShape;
    std::optional<int> colorAreaBorder;
    std::optional<int> colorAreaRadius;
    std::optional<bool> colorAreaGlow;

    bool isEmpty() const;
    bool operator==(const SourceChanges &) const = default;
};
// Wendet die Änderungen an und prüft die Quelle danach (validateSource). Eine Eigenschaft, die
// es bei der Art der Quelle nicht gibt (zum Beispiel loop bei Text), ist ein Fehler.
QString applySourceChanges(Source *source, const SourceChanges &changes);
QString updateSource(Overlay *overlay, const QUuid &sourceId, const SourceChanges &changes);

// Drehung als Text mit einer Nachkommastelle, zum Beispiel 125 → "12.5 °"
QString rotationDisplay(int tenthDegrees);

// Originalgrösse der Dateien (P09b, Entscheid 3): Verweis "media/…" → Grösse in Pixeln, so wie
// die Datei angezeigt wird (Bild mit EXIF-Ausrichtung). Liest der Kern und schickt sie mit dem
// Overlay mit (docs/08-kern-schnittstelle.md); nicht Teil der Overlay-Datei.
using MediaSizes = QHash<QString, QSize>;
// Originalgrösse einer Quelle: Bild und Video aus sizes, Text, Chat, Hintergrund, Farbfläche und
// unbekannte Dateien nullopt.
std::optional<QSize> originalSize(const Source &source, const MediaSizes &sizes);

// Dateien in media/, auf die eine Quelle verweist (P16): Text die Schrift, Bild und Video die
// Datei, Chat beide Schriften (ohne doppelte), Hintergrund und Farbfläche keine.
QStringList sourceMediaReferences(const Source &source);

// Standardlage eines neuen Chats (P16, Plan Abschnitt 2): rechts unten 520 × 640; ist das Overlay
// schmaler oder niedriger, die halbe Breite (rechts) und die ganze Höhe.
inline constexpr int kChatDefaultWidth = 520;
inline constexpr int kChatDefaultHeight = 640;
QRect chatSourceDefaultRect(int overlayWidth, int overlayHeight);

// Standardlage einer neuen Farbfläche (P17, Plan Abschnitt 2): 664 × 384 mittig; ist das Overlay
// schmaler oder niedriger, die Grösse des Overlays bei 0, 0.
QRect colorAreaSourceDefaultRect(int overlayWidth, int overlayHeight);

} // namespace dss
