#include "chatcore.h"

#include "configpaths.h"
#include "coreservice.h"
#include "overlaystore.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonObject>
#include <QTimer>

#include <algorithm>
#include <climits>
#include <utility>

namespace {

// Typ aus den ersten Bytes; der Kern dekodiert nichts (kein Qt Gui). Emotes kommen als PNG, GIF
// oder WebP (emoteImageUrl), GIFs des Chats als GIF.
QByteArray contentTypeOf(const QByteArray &bytes)
{
    if (bytes.startsWith("GIF8"))
        return "image/gif";
    if (bytes.startsWith("\x89PNG"))
        return "image/png";
    if (bytes.startsWith("RIFF") && bytes.mid(8, 4) == "WEBP")
        return "image/webp";
    if (bytes.startsWith("\xFF\xD8\xFF"))
        return "image/jpeg";
    return "application/octet-stream";
}

QString platformName(dss::ChatPlatform platform)
{
    return platform == dss::ChatPlatform::YouTube ? QStringLiteral("youtube") : QStringLiteral("twitch");
}

// Datei des Plattform-Symbols (dieselben zwei Namen wie …/symbol/ im Overlay-Server)
QString symbolFileName(dss::ChatPlatform platform)
{
    return platformName(platform) + QStringLiteral("-farbig.svg");
}

bool validKey(const QString &key)
{
    return key.size() == 64 && std::all_of(key.cbegin(), key.cend(), [](QChar c) {
               return (c >= QLatin1Char('0') && c <= QLatin1Char('9')) || (c >= QLatin1Char('a') && c <= QLatin1Char('f'));
           });
}

} // namespace

ChatCore::ChatCore(dss::events::EventBus *bus, const dss::OverlayStore *store, const Options &options, QObject *parent)
    : QObject(parent), m_store(store), m_symbolDirs(options.symbolDirs),
      m_loader(new dss::EmoteLoader(options.cacheDir, options.endpoints, this)), m_timer(new QTimer(this))
{
    m_clock.start();
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &ChatCore::tick);
    connect(m_loader, &dss::EmoteLoader::indexChanged, this, [this](const dss::EmoteIndex &index) {
        m_index = index;
        updateImages();
        refresh(); // Wörter werden zu Emotes: neuer Umbruch
    });
    connect(m_loader, &dss::EmoteLoader::imageLoaded, this, &ChatCore::onLoaded);
    connect(m_loader, &dss::EmoteLoader::gifLoaded, this, &ChatCore::onLoaded);
    // Neue Nachrichten und Moderation von Twitch und YouTube; den Rest übergeht ChatFeed::add
    m_subscription = bus->subscribe(this, {QStringLiteral("twitch."), QStringLiteral("youtube.")},
                                    [this](const dss::events::Event &event) { onEvent(event); });
}

ChatCore::~ChatCore() = default;

void ChatCore::setChannelId(const std::optional<QString> &channelId)
{
    if (channelId == m_channelId)
        return;
    m_channelId = channelId;
    if (m_listsStarted)
        m_loader->load(m_channelId, true);
}

QString ChatCore::imageKey(const QString &url)
{
    return QString::fromLatin1(QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha256).toHex());
}

std::optional<ChatCore::Image> ChatCore::image(const QUuid &overlayId, const QString &key)
{
    if (!validKey(key))
        return std::nullopt;
    if (syncFeeds()) {
        updateImages();
        refresh();
    }
    if (!m_overlayImages.value(overlayId).contains(key))
        return std::nullopt;
    const auto it = m_images.constFind(key);
    if (it == m_images.cend() || it->bytes.isEmpty())
        return std::nullopt;
    return Image{it->bytes, contentTypeOf(it->bytes), it->gif};
}

const dss::ChatFeed *ChatCore::feed(const QUuid &sourceId) const
{
    const auto it = m_feeds.constFind(sourceId);
    return it == m_feeds.cend() ? nullptr : &it->feed;
}

void ChatCore::onEvent(const dss::events::Event &event)
{
    bool changed = syncFeeds();
    if (!m_feeds.isEmpty()) {
        startLists();
        const qint64 now = nowMs();
        for (Feed &f : m_feeds)
            changed = f.feed.add(event, now) || changed;
    }
    if (changed) {
        updateImages();
        refresh();
        schedule();
    }
}

bool ChatCore::syncFeeds()
{
    // Chat-Quellen aus dem Speicher des Kerns: neue bekommen einen leeren Feed, gelöschte fallen weg
    bool changed = false;
    QSet<QUuid> seen;
    for (const dss::Overlay &o : m_store->overlays()) {
        for (const dss::Source &s : o.sources) {
            if (s.kind != dss::SourceKind::Chat)
                continue;
            seen.insert(s.id);
            auto it = m_feeds.find(s.id);
            if (it == m_feeds.end()) {
                it = m_feeds.insert(s.id, Feed{o.id, {}, s, {}});
                changed = true;
            }
            it->source = s;
            changed = it->feed.setProperties(s.chat) || changed;
        }
    }
    for (auto it = m_feeds.begin(); it != m_feeds.end();) {
        if (seen.contains(it.key())) {
            ++it;
            continue;
        }
        m_dirty.insert(it->overlayId); // Quelle gelöscht: Stand ohne sie schicken
        it = m_feeds.erase(it);
        changed = true;
    }
    return changed;
}

void ChatCore::startLists()
{
    // Erst mit einer Chat-Quelle und einer Nachricht: ein Kern ohne Chat geht nie ins Netz
    if (std::exchange(m_listsStarted, true))
        return;
    // Der Kern dekodiert nicht, die Seite kann WebP: immer mit WebP
    m_loader->load(m_channelId, true);
}

void ChatCore::updateImages()
{
    // Bilder aller Nachrichten: animiert, wenn das Emote es ist (die Seite zeigt es so)
    struct Start
    {
        QString key;
        std::optional<dss::Emote> emote;
        QString gif;
    };
    QHash<QUuid, QSet<QString>> overlayImages;
    QSet<QString> wanted;
    QList<Start> starts;
    const auto want = [&](const QUuid &overlayId, const QString &key, const Start &start) {
        overlayImages[overlayId].insert(key);
        if (!m_images.contains(key) && !wanted.contains(key))
            starts.append(start);
        wanted.insert(key);
    };
    for (const Feed &f : std::as_const(m_feeds)) {
        for (const dss::ChatFeedMessage &m : f.feed.messages()) {
            for (const dss::ChatSegment &segment : dss::chatSegments(m.fragments, m_index)) {
                if (!segment.emote)
                    continue;
                const QUrl url = dss::emoteImageUrl(*segment.emote, true, true);
                if (url.isEmpty())
                    continue;
                const QString key = imageKey(url.toString());
                want(f.overlayId, key, {key, segment.emote, {}});
            }
            for (const dss::ChatGif &gif : dss::chatGifs(m.fragments)) {
                const QString key = imageKey(gif.url);
                want(f.overlayId, key, {key, std::nullopt, gif.url});
            }
        }
    }
    // Was keine Nachricht mehr zeigt, fällt aus dem Arbeitsspeicher (GIFs: nur dort, Emotes
    // bleiben im Zwischenspeicher des Loaders)
    for (auto it = m_images.begin(); it != m_images.end();) {
        if (wanted.contains(it.key()))
            ++it;
        else
            it = m_images.erase(it);
    }
    m_overlayImages = overlayImages;
    for (const Start &s : std::as_const(starts)) {
        m_images.insert(s.key, Entry{!s.emote, false, {}});
        const QString started = s.emote ? m_loader->image(*s.emote, true) : m_loader->gif(s.gif);
        if (started.isEmpty())
            m_images[s.key].loaded = true; // nicht erlaubt: das Wort bleibt Text
    }
}

void ChatCore::onLoaded(const QString &url, const QByteArray &bytes)
{
    // Inzwischen nicht mehr gezeigt: die Bytes werden nicht behalten
    const auto it = m_images.find(imageKey(url));
    if (it == m_images.end())
        return;
    it->loaded = true;
    it->bytes = bytes;
    // P16 N1: Erst jetzt wird aus dem Wort das Bild bzw. bekommt das GIF seine Zeile (Grösse aus
    // dem Kopf der Datei); ohne Bytes bleibt es beim Wort bzw. ohne Zeile
    if (!bytes.isEmpty())
        refresh();
}

bool ChatCore::emoteReady(const dss::Emote &emote) const
{
    const QUrl url = dss::emoteImageUrl(emote, true, true);
    return !url.isEmpty() && !m_images.value(imageKey(url.toString())).bytes.isEmpty();
}

void ChatCore::schedule()
{
    const qint64 now = nowMs();
    qint64 next = -1;
    for (const Feed &f : std::as_const(m_feeds)) {
        const qint64 n = f.feed.nextChangeMs(now);
        if (n >= 0 && (next < 0 || n < next))
            next = n;
    }
    if (next < 0) {
        m_timer->stop();
        return;
    }
    m_timer->start(int(std::clamp<qint64>(next - now, kTickMs, INT_MAX)));
}

void ChatCore::tick()
{
    bool changed = syncFeeds();
    const qint64 now = nowMs();
    for (Feed &f : m_feeds)
        changed = f.feed.removeExpired(now) || changed;
    if (changed) {
        updateImages();
        refresh();
    }
    schedule();
}

// --- P16 A5: fertiger Stand für overlay_chat und SSE chat (Plan P16, 3.2) ---

void ChatCore::overlaysChanged()
{
    // Auch ohne Änderung an der Liste: Kasten, Schrift oder Grösse ändern den Umbruch
    if (syncFeeds())
        updateImages();
    refresh();
    schedule();
}

QStringList ChatCore::demoEmoteNames()
{
    // Wie onEvent: Listen erst mit einer Chat-Quelle, ein Kern ohne Chat geht nie ins Netz
    if (syncFeeds()) {
        updateImages();
        refresh();
    }
    if (!m_feeds.isEmpty())
        startLists();
    QStringList animated;
    QStringList still;
    for (const dss::EmoteProvider provider : {dss::EmoteProvider::Bttv, dss::EmoteProvider::SevenTv, dss::EmoteProvider::Ffz}) {
        for (const dss::Emote &e : m_index.list(provider, false)) {
            // Nur, was der Index unter dem Namen auch zeigt (eine Kanal-Liste hat Vorrang)
            const dss::Emote *found = m_index.find(e.name);
            if (e.zeroWidth || !found || found->provider != e.provider || found->id != e.id)
                continue;
            QStringList &target = e.animated ? animated : still;
            if (!target.contains(e.name))
                target.append(e.name);
        }
    }
    return (animated + still).mid(0, kDemoEmoteNames);
}

const dss::ChatFont *ChatCore::font(const QString &reference)
{
    if (const auto it = m_fonts.constFind(reference); it != m_fonts.cend())
        return &*it;
    if (reference.isEmpty() || m_badFonts.contains(reference))
        return nullptr;
    // Verweise media/<sha256>.<endung>: die Datei ändert sich unter demselben Namen nie
    QFile f(m_store->dataDir() + QLatin1Char('/') + reference);
    dss::ChatFont font;
    if (!f.open(QIODevice::ReadOnly) || !font.load(f.readAll())) {
        m_badFonts.insert(reference);
        qWarning("Chat-Quelle: Schrift %s nicht lesbar, keine Nachrichten", qPrintable(reference));
        return nullptr;
    }
    return &*m_fonts.insert(reference, font);
}

QSize ChatCore::gifSize(const QString &url) const
{
    // Logischer Bildschirm im Kopf der GIF-Datei: Breite und Höhe in Bytes 6 bis 9, little endian
    // (https://www.w3.org/Graphics/GIF/spec-gif89a.txt, «Logical Screen Descriptor»)
    const QByteArray bytes = m_images.value(imageKey(url)).bytes;
    if (bytes.size() < 10 || !bytes.startsWith("GIF8"))
        return {};
    const auto u16 = [&bytes](int i) { return int(uchar(bytes.at(i))) | int(uchar(bytes.at(i + 1))) << 8; };
    const QSize size(u16(6), u16(8));
    return size.width() > 0 && size.height() > 0 ? size : QSize();
}

dss::ChatSourceInfo ChatCore::layoutSource(const Feed &f)
{
    dss::ChatSourceInfo info;
    info.overlayId = f.overlayId;
    info.source = f.source.id;
    const dss::ChatProperties &p = f.source.chat;
    const dss::ChatFont *textFont = font(p.fontFile);
    const dss::ChatFont *nameFont = font(p.nameFontFile);
    if (!textFont || !nameFont)
        return info;
    dss::ChatLayoutParams params;
    params.boxWidth = f.source.width;
    params.boxHeight = f.source.height;
    params.fontSize = p.fontSize;
    params.maxMessages = p.maxMessages;
    params.platformIcon = p.platformIcon;
    params.newestAt = p.newestAt; // P17 C1: ein Wechsel ändert tops, refresh() schickt neu
    const QList<dss::ChatFeedMessage> &messages = f.feed.messages();
    QList<dss::ChatMessageLayout> layouts;
    QList<double> heights;
    for (const dss::ChatFeedMessage &m : messages) {
        const bool iconShown = !dss::findSymbolFile(symbolFileName(m.platform), m_symbolDirs).isEmpty();
        layouts.append(dss::layoutChatMessage(m, m_index, *textFont, *nameFont, params, iconShown,
                                              [this](const QString &url) { return gifSize(url); },
                                              [this](const dss::Emote &e) { return emoteReady(e); }));
        heights.append(layouts.last().height);
    }
    const dss::ChatBoxLayout box = dss::chatBoxLayout(heights, params);
    for (int i = 0; i < box.count(); ++i) {
        const dss::ChatFeedMessage &m = messages.at(box.first + i);
        const dss::ChatMessageLayout &l = layouts.at(box.first + i);
        dss::ChatMessageInfo out;
        out.id = platformName(m.platform) + QLatin1Char(':') + m.messageId;
        out.platform = platformName(m.platform);
        out.name = l.name;
        out.nameColor = m.nameColor;
        out.icon = l.icon;
        out.iconSize = l.iconSize;
        out.nameX = l.nameX;
        out.lineHeight = l.lineHeight;
        out.nameBaseline = l.nameBaseline;
        out.textBaseline = l.textBaseline;
        out.height = l.height;
        out.top = box.tops.at(i);
        out.ageMs = m.arrivedMs; // Ankunft; sources() rechnet das Alter
        if (p.fadeAfterS > 0)
            out.fadeAtMs = qint64(p.fadeAfterS) * 1000;
        for (const dss::ChatLayoutLine &line : l.lines) {
            dss::ChatLineInfo li{line.y, {}};
            for (const dss::ChatLayoutRun &run : line.runs) {
                dss::ChatRunInfo r{run.text, {}, run.x, run.width, 0, false, false};
                const QUrl url = run.emote ? dss::emoteImageUrl(*run.emote, true, true) : QUrl();
                if (!url.isEmpty()) {
                    r.emote = imageKey(url.toString());
                    r.height = run.height;
                    r.animated = run.emote->animated;
                    r.overlay = run.overlay;
                    info.images.insert(r.emote, url.toString());
                }
                li.runs.append(r);
            }
            out.lines.append(li);
        }
        for (const dss::ChatLayoutGif &g : l.gifs) {
            const QString key = imageKey(g.gif.url);
            out.gifs.append({key, g.x, g.y, g.width, g.height});
            info.images.insert(key, g.gif.url);
        }
        info.messages.append(out);
    }
    return info;
}

void ChatCore::refresh()
{
    QSet<QUuid> changedOverlays = std::exchange(m_dirty, {});
    for (Feed &f : m_feeds) {
        dss::ChatSourceInfo state = layoutSource(f);
        if (state == f.state)
            continue;
        f.state = state;
        changedOverlays.insert(f.overlayId);
    }
    for (const QUuid &id : std::as_const(changedOverlays))
        emit changed(id);
}

QList<dss::ChatSourceInfo> ChatCore::sources()
{
    return sources(QUuid());
}

QList<dss::ChatSourceInfo> ChatCore::sources(const QUuid &overlayId)
{
    // Reihenfolge wie im Speicher (Overlays, dann Quellen); Alter auf jetzt. Null = alle Overlays.
    if (syncFeeds()) {
        updateImages();
        refresh();
    }
    const qint64 now = nowMs();
    QList<dss::ChatSourceInfo> result;
    for (const dss::Overlay &o : m_store->overlays()) {
        if (!overlayId.isNull() && o.id != overlayId)
            continue;
        for (const dss::Source &s : o.sources) {
            const auto it = m_feeds.constFind(s.id);
            if (it == m_feeds.cend())
                continue;
            dss::ChatSourceInfo info = it->state;
            for (dss::ChatMessageInfo &m : info.messages)
                m.ageMs = std::max<qint64>(0, now - m.ageMs);
            result.append(info);
        }
    }
    return result;
}

QJsonObject ChatCore::pageData(const QUuid &overlayId)
{
    // SSE chat: {"sources": {"<quelle>": {"messages": […]}}}; ohne Chat-Quelle leer
    QJsonObject result;
    for (const dss::ChatSourceInfo &s : sources(overlayId))
        result.insert(s.source.toString(QUuid::WithoutBraces), dss::chatSourceToJson(s, false));
    return result.isEmpty() ? QJsonObject() : QJsonObject{{QStringLiteral("sources"), result}};
}

// --- P16 A5: Anschluss an CoreService (eigene Datei je Spur, Plan P16, 8.2) ---

void CoreService::setChatCore(ChatCore *chat)
{
    m_chat = chat;
    connect(chat, &ChatCore::changed, this, [this] { broadcast(overlayChatMessage()); });
}

QJsonObject CoreService::overlayChatMessage() const
{
    return dss::overlayChatMessage(m_chat ? m_chat->sources() : QList<dss::ChatSourceInfo>());
}
