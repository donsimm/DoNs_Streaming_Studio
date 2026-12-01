#include "chatcore.h"

#include "overlaystore.h"

#include <QCryptographicHash>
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

bool validKey(const QString &key)
{
    return key.size() == 64 && std::all_of(key.cbegin(), key.cend(), [](QChar c) {
               return (c >= QLatin1Char('0') && c <= QLatin1Char('9')) || (c >= QLatin1Char('a') && c <= QLatin1Char('f'));
           });
}

} // namespace

ChatCore::ChatCore(dss::events::EventBus *bus, const dss::OverlayStore *store, const Options &options, QObject *parent)
    : QObject(parent), m_store(store), m_loader(new dss::EmoteLoader(options.cacheDir, options.endpoints, this)),
      m_timer(new QTimer(this))
{
    m_clock.start();
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &ChatCore::tick);
    connect(m_loader, &dss::EmoteLoader::indexChanged, this, [this](const dss::EmoteIndex &index) {
        m_index = index;
        updateImages();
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
    if (syncFeeds())
        updateImages();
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
                it = m_feeds.insert(s.id, Feed{o.id, {}});
                changed = true;
            }
            changed = it->feed.setProperties(s.chat) || changed;
        }
    }
    for (auto it = m_feeds.begin(); it != m_feeds.end();) {
        if (seen.contains(it.key())) {
            ++it;
            continue;
        }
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
    if (changed)
        updateImages();
    schedule();
}
