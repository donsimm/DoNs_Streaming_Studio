#include "overlay.h"

#include <QRegularExpression>
#include <QSet>

namespace dss {

QString sourceKindName(SourceKind kind)
{
    switch (kind) {
    case SourceKind::Text:
        return QStringLiteral("text");
    case SourceKind::Image:
        return QStringLiteral("image");
    case SourceKind::Video:
        return QStringLiteral("video");
    case SourceKind::Chat:
        return QStringLiteral("chat");
    case SourceKind::Background:
        return QStringLiteral("background");
    case SourceKind::ColorArea:
        return QStringLiteral("color_area");
    }
    return {};
}

bool sourceKindFromName(const QString &name, SourceKind *kind)
{
    for (SourceKind k : {SourceKind::Text, SourceKind::Image, SourceKind::Video, SourceKind::Chat,
                         SourceKind::Background, SourceKind::ColorArea}) {
        if (name == sourceKindName(k)) {
            *kind = k;
            return true;
        }
    }
    return false;
}

QString textAlignName(TextAlign align)
{
    switch (align) {
    case TextAlign::Left:
        return QStringLiteral("left");
    case TextAlign::Center:
        return QStringLiteral("center");
    case TextAlign::Right:
        return QStringLiteral("right");
    }
    return {};
}

bool textAlignFromName(const QString &name, TextAlign *align)
{
    for (TextAlign a : {TextAlign::Left, TextAlign::Center, TextAlign::Right}) {
        if (name == textAlignName(a)) {
            *align = a;
            return true;
        }
    }
    return false;
}

QString chatPlatformsName(ChatPlatforms platforms)
{
    switch (platforms) {
    case ChatPlatforms::Twitch:
        return QStringLiteral("twitch");
    case ChatPlatforms::YouTube:
        return QStringLiteral("youtube");
    case ChatPlatforms::Both:
        return QStringLiteral("both");
    }
    return {};
}

bool chatPlatformsFromName(const QString &name, ChatPlatforms *platforms)
{
    for (ChatPlatforms p : {ChatPlatforms::Twitch, ChatPlatforms::YouTube, ChatPlatforms::Both}) {
        if (name == chatPlatformsName(p)) {
            *platforms = p;
            return true;
        }
    }
    return false;
}

QString hueModeName(HueMode mode)
{
    switch (mode) {
    case HueMode::Vote:
        return QStringLiteral("vote");
    case HueMode::Fixed:
        return QStringLiteral("fixed");
    }
    return {};
}

bool hueModeFromName(const QString &name, HueMode *mode)
{
    for (HueMode m : {HueMode::Vote, HueMode::Fixed}) {
        if (name == hueModeName(m)) {
            *mode = m;
            return true;
        }
    }
    return false;
}

QString chatNewestAtName(ChatNewestAt newestAt)
{
    switch (newestAt) {
    case ChatNewestAt::Bottom:
        return QStringLiteral("bottom");
    case ChatNewestAt::Top:
        return QStringLiteral("top");
    }
    return {};
}

bool chatNewestAtFromName(const QString &name, ChatNewestAt *newestAt)
{
    for (ChatNewestAt n : {ChatNewestAt::Bottom, ChatNewestAt::Top}) {
        if (name == chatNewestAtName(n)) {
            *newestAt = n;
            return true;
        }
    }
    return false;
}

QString colorAreaShapeName(ColorAreaShape shape)
{
    switch (shape) {
    case ColorAreaShape::Frame:
        return QStringLiteral("frame");
    case ColorAreaShape::Fill:
        return QStringLiteral("fill");
    }
    return {};
}

bool colorAreaShapeFromName(const QString &name, ColorAreaShape *shape)
{
    for (ColorAreaShape s : {ColorAreaShape::Frame, ColorAreaShape::Fill}) {
        if (name == colorAreaShapeName(s)) {
            *shape = s;
            return true;
        }
    }
    return false;
}

QString validateOverlayName(const QString &name)
{
    if (name.trimmed().isEmpty())
        return QStringLiteral("Der Name des Overlays darf nicht leer sein.");
    return {};
}

QString validateOverlaySize(int width, int height)
{
    if (width < kOverlayMinSize || width > kOverlayMaxWidth)
        return QStringLiteral("Breite %1 ungültig, erlaubt sind %2 bis %3 Pixel.")
            .arg(width).arg(kOverlayMinSize).arg(kOverlayMaxWidth);
    if (height < kOverlayMinSize || height > kOverlayMaxHeight)
        return QStringLiteral("Höhe %1 ungültig, erlaubt sind %2 bis %3 Pixel.")
            .arg(height).arg(kOverlayMinSize).arg(kOverlayMaxHeight);
    return {};
}

QString validateAddress(const QString &address)
{
    static const QRegularExpression pattern(QStringLiteral("^[a-z0-9]+(-[a-z0-9]+)*$"));
    if (!pattern.match(address).hasMatch())
        return QStringLiteral("Adresse «%1» ungültig, erlaubt sind a-z, 0-9 und einzelne «-» "
                              "zwischen diesen Zeichen.").arg(address);
    return {};
}

QString validateSourceGeometry(int width, int height, int rotation)
{
    if (width < kSourceMinSize)
        return QStringLiteral("Breite %1 ungültig, mindestens %2 Pixel.").arg(width).arg(kSourceMinSize);
    if (height < kSourceMinSize)
        return QStringLiteral("Höhe %1 ungültig, mindestens %2 Pixel.").arg(height).arg(kSourceMinSize);
    if (rotation < kRotationMin || rotation > kRotationMax)
        return QStringLiteral("Drehung %1 ungültig, erlaubt sind %2 bis %3 Zehntelgrad.")
            .arg(rotation).arg(kRotationMin).arg(kRotationMax);
    return {};
}

QString validateMediaReference(const QString &reference)
{
    // Form siehe docs/06-overlay-format.md: media/<SHA-256 in Kleinbuchstaben>[.<endung>]
    static const QRegularExpression pattern(
        QStringLiteral("^media/[0-9a-f]{64}(\\.[a-z0-9]{1,10})?$"));
    if (!pattern.match(reference).hasMatch())
        return QStringLiteral("Dateiverweis «%1» ungültig, erwartet media/<SHA-256>.<Endung>.")
            .arg(reference);
    return {};
}

QString validateColor(const QString &color)
{
    static const QRegularExpression pattern(QStringLiteral("^#[0-9A-Fa-f]{8}$"));
    if (!pattern.match(color).hasMatch())
        return QStringLiteral("Farbe «%1» ungültig, erwartet #RRGGBBAA.").arg(color);
    return {};
}

QString validateTextProperties(const TextProperties &text)
{
    if (const QString e = validateMediaReference(text.fontFile); !e.isEmpty())
        return QStringLiteral("Schriftdatei: ") + e;
    if (text.weight < kFontWeightMin || text.weight > kFontWeightMax)
        return QStringLiteral("Gewicht %1 ungültig, erlaubt sind %2 bis %3.")
            .arg(text.weight).arg(kFontWeightMin).arg(kFontWeightMax);
    if (text.fontSize < kFontSizeMin)
        return QStringLiteral("Schriftgrösse %1 ungültig, mindestens %2 Pixel.")
            .arg(text.fontSize).arg(kFontSizeMin);
    if (const QString e = validateColor(text.color); !e.isEmpty())
        return e;
    return {};
}

// Wert innerhalb [min, max], sonst eine Meldung «<was> <wert> ungültig, erlaubt sind …»
static QString checkRange(const QString &what, int value, int min, int max, const QString &unit = {})
{
    if (value >= min && value <= max)
        return {};
    return QStringLiteral("%1 %2 ungültig, erlaubt sind %3 bis %4%5.")
        .arg(what).arg(value).arg(min).arg(max).arg(unit);
}

QString validateChatProperties(const ChatProperties &chat)
{
    if (const QString e = validateMediaReference(chat.fontFile); !e.isEmpty())
        return QStringLiteral("Schriftdatei: ") + e;
    if (const QString e = validateMediaReference(chat.nameFontFile); !e.isEmpty())
        return QStringLiteral("Schriftdatei des Namens: ") + e;
    if (const QString e = checkRange(QStringLiteral("Schriftgrösse"), chat.fontSize,
                                     kChatFontSizeMin, kChatFontSizeMax, QStringLiteral(" Pixel"));
        !e.isEmpty())
        return e;
    if (const QString e = checkRange(QStringLiteral("Anzahl Nachrichten"), chat.maxMessages, 0,
                                     kChatMaxMessagesMax);
        !e.isEmpty())
        return e;
    if (const QString e = checkRange(QStringLiteral("Ausblenden nach"), chat.fadeAfterS, 0,
                                     kChatFadeAfterMax, QStringLiteral(" Sekunden"));
        !e.isEmpty())
        return e;
    return validateColor(chat.textColor);
}

QString validateBackgroundProperties(const BackgroundProperties &background)
{
    if (const QString e = checkRange(QStringLiteral("Farbton"), background.hue, 0, kHueMax);
        !e.isEmpty())
        return e;
    if (const QString e = checkRange(QStringLiteral("Sättigung"), background.saturation, 0,
                                     kSaturationMax, QStringLiteral(" %"));
        !e.isEmpty())
        return e;
    if (const QString e = checkRange(QStringLiteral("Glow"), background.glow, 0, kGlowMax,
                                     QStringLiteral(" %"));
        !e.isEmpty())
        return e;
    return checkRange(QStringLiteral("Höhe der Leiste"), background.barHeight, kBarHeightMin,
                      kBarHeightMax, QStringLiteral(" Pixel"));
}

QString validateColorAreaProperties(const ColorAreaProperties &colorArea)
{
    if (const QString e = checkRange(QStringLiteral("Randbreite"), colorArea.border,
                                     kColorAreaBorderMin, kColorAreaBorderMax,
                                     QStringLiteral(" Pixel"));
        !e.isEmpty())
        return e;
    return checkRange(QStringLiteral("Eckenrundung"), colorArea.radius, 0, kColorAreaRadiusMax,
                      QStringLiteral(" Pixel"));
}

QString validateSource(const Source &source)
{
    if (source.id.isNull())
        return QStringLiteral("Die Quelle hat keine Kennung.");
    if (source.name.trimmed().isEmpty())
        return QStringLiteral("Der Name der Quelle darf nicht leer sein.");
    if (const QString e = validateSourceGeometry(source.width, source.height, source.rotation);
        !e.isEmpty())
        return e;
    // Wiederholen wird nur bei Video gespeichert; anderswo ginge der Wert beim Speichern verloren.
    if (source.loop && source.kind != SourceKind::Video)
        return QStringLiteral("Wiederholen gibt es nur bei Quellen der Art Video.");
    if (source.holdAtEnd && source.kind != SourceKind::Video)
        return QStringLiteral("Am Ende anhalten gibt es nur bei Quellen der Art Video.");
    if ((source.volume != kVolumeMax || source.muted) && source.kind != SourceKind::Video)
        return QStringLiteral("Lautstärke und Stumm gibt es nur bei Quellen der Art Video.");
    if (source.volume < kVolumeMin || source.volume > kVolumeMax)
        return QStringLiteral("Lautstärke %1 ungültig, erlaubt sind %2 bis %3 %.")
            .arg(source.volume).arg(kVolumeMin).arg(kVolumeMax);
    switch (source.kind) {
    case SourceKind::Text:
        return validateTextProperties(source.text);
    case SourceKind::Image:
    case SourceKind::Video:
        return validateMediaReference(source.file);
    case SourceKind::Chat:
        return validateChatProperties(source.chat);
    case SourceKind::Background:
        return validateBackgroundProperties(source.background);
    case SourceKind::ColorArea:
        return validateColorAreaProperties(source.colorArea);
    }
    return QStringLiteral("Unbekannte Art der Quelle.");
}

QString validateOverlay(const Overlay &overlay)
{
    if (overlay.id.isNull())
        return QStringLiteral("Das Overlay hat keine Kennung.");
    if (const QString e = validateOverlayName(overlay.name); !e.isEmpty())
        return e;
    if (const QString e = validateAddress(overlay.address); !e.isEmpty())
        return e;
    if (const QString e = validateOverlaySize(overlay.width, overlay.height); !e.isEmpty())
        return e;
    QSet<QUuid> ids;
    for (qsizetype i = 0; i < overlay.sources.size(); ++i) {
        const Source &source = overlay.sources.at(i);
        if (const QString e = validateSource(source); !e.isEmpty())
            return QStringLiteral("Quelle %1: %2").arg(i + 1).arg(e);
        if (ids.contains(source.id))
            return QStringLiteral("Quelle %1: Kennung %2 kommt mehrfach vor.")
                .arg(i + 1).arg(source.id.toString(QUuid::WithoutBraces));
        ids.insert(source.id);
    }
    return {};
}

QString setOverlaySize(Overlay *overlay, int width, int height)
{
    if (const QString e = validateOverlaySize(width, height); !e.isEmpty())
        return e;
    overlay->width = width;
    overlay->height = height;
    return {};
}

int sourceIndex(const Overlay &overlay, const QUuid &sourceId)
{
    for (qsizetype i = 0; i < overlay.sources.size(); ++i) {
        if (overlay.sources.at(i).id == sourceId)
            return int(i);
    }
    return -1;
}

static QString unknownSource(const QUuid &sourceId)
{
    return QStringLiteral("Quelle %1 nicht gefunden.").arg(sourceId.toString(QUuid::WithoutBraces));
}

QString addSource(Overlay *overlay, const Source &source)
{
    if (const QString e = validateSource(source); !e.isEmpty())
        return e;
    if (sourceIndex(*overlay, source.id) >= 0)
        return QStringLiteral("Kennung %1 ist schon vergeben.")
            .arg(source.id.toString(QUuid::WithoutBraces));
    overlay->sources.append(source); // neue Quelle liegt zuoberst
    return {};
}

QString removeSource(Overlay *overlay, const QUuid &sourceId)
{
    const int index = sourceIndex(*overlay, sourceId);
    if (index < 0)
        return unknownSource(sourceId);
    overlay->sources.removeAt(index);
    return {};
}

QString moveSourceForward(Overlay *overlay, const QUuid &sourceId)
{
    const int index = sourceIndex(*overlay, sourceId);
    if (index < 0)
        return unknownSource(sourceId);
    if (index == overlay->sources.size() - 1)
        return QStringLiteral("Die Quelle liegt bereits ganz vorne.");
    overlay->sources.swapItemsAt(index, index + 1);
    return {};
}

QString moveSourceBackward(Overlay *overlay, const QUuid &sourceId)
{
    const int index = sourceIndex(*overlay, sourceId);
    if (index < 0)
        return unknownSource(sourceId);
    if (index == 0)
        return QStringLiteral("Die Quelle liegt bereits ganz hinten.");
    overlay->sources.swapItemsAt(index, index - 1);
    return {};
}

QString setSourceVisible(Overlay *overlay, const QUuid &sourceId, bool visible)
{
    const int index = sourceIndex(*overlay, sourceId);
    if (index < 0)
        return unknownSource(sourceId);
    overlay->sources[index].visible = visible;
    return {};
}

QString setSourceGeometry(Overlay *overlay, const QUuid &sourceId, int x, int y, int width,
                          int height, int rotation)
{
    const int index = sourceIndex(*overlay, sourceId);
    if (index < 0)
        return unknownSource(sourceId);
    if (const QString e = validateSourceGeometry(width, height, rotation); !e.isEmpty())
        return e;
    Source &source = overlay->sources[index];
    source.x = x;
    source.y = y;
    source.width = width;
    source.height = height;
    source.rotation = rotation;
    return {};
}

QString moveSource(Overlay *overlay, const QUuid &sourceId, int index)
{
    const int from = sourceIndex(*overlay, sourceId);
    if (from < 0)
        return unknownSource(sourceId);
    if (index < 0 || index >= overlay->sources.size())
        return QStringLiteral("Stelle %1 ungültig, erlaubt sind 0 bis %2.")
            .arg(index).arg(overlay->sources.size() - 1);
    overlay->sources.move(from, index);
    return {};
}

bool SourceChanges::isEmpty() const
{
    return *this == SourceChanges();
}

QString applySourceChanges(Source *source, const SourceChanges &changes)
{
    if (changes.isEmpty())
        return QStringLiteral("Keine Änderung angegeben.");
    const bool textOnly = changes.content || changes.fontSize || changes.color || changes.align;
    if (textOnly && source->kind != SourceKind::Text)
        return QStringLiteral("Inhalt, Schriftgrösse, Farbe und Ausrichtung gibt es nur bei Quellen "
                              "der Art Text.");
    if (changes.loop && source->kind != SourceKind::Video)
        return QStringLiteral("Wiederholen gibt es nur bei Quellen der Art Video.");
    if (changes.holdAtEnd && source->kind != SourceKind::Video)
        return QStringLiteral("Am Ende anhalten gibt es nur bei Quellen der Art Video.");
    if ((changes.volume || changes.muted) && source->kind != SourceKind::Video)
        return QStringLiteral("Lautstärke und Stumm gibt es nur bei Quellen der Art Video.");
    // P16 A8
    const bool chatOnly = changes.chatPlatforms || changes.chatFontSize || changes.chatMaxMessages
                          || changes.chatFadeAfterS || changes.chatTextColor || changes.chatShadow
                          || changes.chatPlatformIcon || changes.chatNewestAt;
    if (chatOnly && source->kind != SourceKind::Chat)
        return QStringLiteral("Plattform, Höchstzahl, Ausblenden, Schatten, Plattform-Symbol und "
                              "neue Nachrichten gibt es nur bei Quellen der Art Chat.");
    // P17 G2
    const bool colorAreaOnly = changes.colorAreaShape || changes.colorAreaBorder
                               || changes.colorAreaRadius || changes.colorAreaGlow;
    if (colorAreaOnly && source->kind != SourceKind::ColorArea)
        return QStringLiteral("Form, Randbreite, Eckenrundung und Glow gibt es nur bei Quellen der "
                              "Art Farbfläche.");
    // P16 B7
    const bool backgroundOnly = changes.hueMode || changes.hue || changes.saturation || changes.glow
                                || changes.bar || changes.barHeight;
    if (backgroundOnly && source->kind != SourceKind::Background)
        return QStringLiteral("Farbe, Farbton, Sättigung, Glow und Farbleiste gibt es nur bei "
                              "Quellen der Art Hintergrund.");
    Source changed = *source;
    if (changes.name)
        changed.name = *changes.name;
    if (changes.x)
        changed.x = *changes.x;
    if (changes.y)
        changed.y = *changes.y;
    if (changes.width)
        changed.width = *changes.width;
    if (changes.height)
        changed.height = *changes.height;
    if (changes.rotation)
        changed.rotation = *changes.rotation;
    if (changes.flipHorizontal)
        changed.flipHorizontal = *changes.flipHorizontal;
    if (changes.flipVertical)
        changed.flipVertical = *changes.flipVertical;
    if (changes.visible)
        changed.visible = *changes.visible;
    if (changes.loop)
        changed.loop = *changes.loop;
    if (changes.holdAtEnd)
        changed.holdAtEnd = *changes.holdAtEnd;
    if (changes.volume)
        changed.volume = *changes.volume;
    if (changes.muted)
        changed.muted = *changes.muted;
    if (changes.content)
        changed.text.content = *changes.content;
    if (changes.fontSize)
        changed.text.fontSize = *changes.fontSize;
    if (changes.color)
        changed.text.color = *changes.color;
    if (changes.align)
        changed.text.align = *changes.align;
    if (changes.chatPlatforms)
        changed.chat.platforms = *changes.chatPlatforms;
    if (changes.chatFontSize)
        changed.chat.fontSize = *changes.chatFontSize;
    if (changes.chatMaxMessages)
        changed.chat.maxMessages = *changes.chatMaxMessages;
    if (changes.chatFadeAfterS)
        changed.chat.fadeAfterS = *changes.chatFadeAfterS;
    if (changes.chatTextColor)
        changed.chat.textColor = *changes.chatTextColor;
    if (changes.chatShadow)
        changed.chat.shadow = *changes.chatShadow;
    if (changes.chatPlatformIcon)
        changed.chat.platformIcon = *changes.chatPlatformIcon;
    if (changes.hueMode)
        changed.background.hueMode = *changes.hueMode;
    if (changes.hue)
        changed.background.hue = *changes.hue;
    if (changes.saturation)
        changed.background.saturation = *changes.saturation;
    if (changes.glow)
        changed.background.glow = *changes.glow;
    if (changes.bar)
        changed.background.bar = *changes.bar;
    if (changes.barHeight)
        changed.background.barHeight = *changes.barHeight;
    if (changes.chatNewestAt)
        changed.chat.newestAt = *changes.chatNewestAt;
    if (changes.colorAreaShape)
        changed.colorArea.shape = *changes.colorAreaShape;
    if (changes.colorAreaBorder)
        changed.colorArea.border = *changes.colorAreaBorder;
    if (changes.colorAreaRadius)
        changed.colorArea.radius = *changes.colorAreaRadius;
    if (changes.colorAreaGlow)
        changed.colorArea.glow = *changes.colorAreaGlow;
    if (const QString e = validateSource(changed); !e.isEmpty())
        return e;
    *source = changed;
    return {};
}

QString updateSource(Overlay *overlay, const QUuid &sourceId, const SourceChanges &changes)
{
    const int index = sourceIndex(*overlay, sourceId);
    if (index < 0)
        return unknownSource(sourceId);
    return applySourceChanges(&overlay->sources[index], changes);
}

QString rotationDisplay(int tenthDegrees)
{
    return QStringLiteral("%1.%2 °").arg(tenthDegrees / 10).arg(tenthDegrees % 10);
}

std::optional<QSize> originalSize(const Source &source, const MediaSizes &sizes)
{
    if (source.kind != SourceKind::Image && source.kind != SourceKind::Video)
        return std::nullopt;
    const auto it = sizes.constFind(source.file);
    if (it == sizes.constEnd() || it->width() < kSourceMinSize || it->height() < kSourceMinSize)
        return std::nullopt;
    return *it;
}

QStringList sourceMediaReferences(const Source &source)
{
    switch (source.kind) {
    case SourceKind::Text:
        return {source.text.fontFile};
    case SourceKind::Image:
    case SourceKind::Video:
        return {source.file};
    case SourceKind::Chat:
        if (source.chat.nameFontFile == source.chat.fontFile)
            return {source.chat.fontFile};
        return {source.chat.fontFile, source.chat.nameFontFile};
    case SourceKind::Background:
    case SourceKind::ColorArea:
        return {};
    }
    return {};
}

QRect chatSourceDefaultRect(int overlayWidth, int overlayHeight)
{
    if (overlayWidth >= kChatDefaultWidth && overlayHeight >= kChatDefaultHeight)
        return QRect(overlayWidth - kChatDefaultWidth, overlayHeight - kChatDefaultHeight,
                     kChatDefaultWidth, kChatDefaultHeight);
    const int width = std::max(kSourceMinSize, overlayWidth / 2);
    return QRect(overlayWidth - width, 0, width, overlayHeight);
}

QRect colorAreaSourceDefaultRect(int overlayWidth, int overlayHeight)
{
    if (overlayWidth >= kColorAreaDefaultWidth && overlayHeight >= kColorAreaDefaultHeight)
        return QRect((overlayWidth - kColorAreaDefaultWidth) / 2,
                     (overlayHeight - kColorAreaDefaultHeight) / 2, kColorAreaDefaultWidth,
                     kColorAreaDefaultHeight);
    return QRect(0, 0, overlayWidth, overlayHeight);
}

} // namespace dss
