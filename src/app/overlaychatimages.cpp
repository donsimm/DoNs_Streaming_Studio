#include "overlaychatimages.h"

namespace {

// Grenzen wie im Reiter «Chat-Bot» (Bytes, Seiten, Bilder), aber ohne Skalieren (Höhe 0)
constexpr dss::EmoteImageLimits kEmoteLimits{
    .height = 0, .maxWidthFactor = 4, .maxBytes = dss::kEmoteImageMaxBytes, .maxSide = 512, .maxFrames = 256};
constexpr dss::EmoteImageLimits kGifLimits{
    .height = 0, .maxWidthFactor = 4, .maxBytes = dss::kGifMaxBytes, .maxSide = 1024, .maxFrames = 256};

} // namespace

QMap<QString, bool> OverlayChatImages::takeMissing(const QMap<QString, bool> &wanted, bool *removed)
{
    bool gone = false;
    for (const QString &url : m_gifs.keys()) {
        if (!wanted.contains(url)) {
            m_gifs.remove(url);
            gone = true;
        }
    }
    // Nicht mehr gezeigt: beim nächsten Mal wieder bestellen (GIFs liegen nirgends sonst)
    for (auto it = m_requested.begin(); it != m_requested.end();) {
        if (wanted.contains(*it))
            ++it;
        else
            it = m_requested.erase(it);
    }
    QMap<QString, bool> missing;
    for (auto it = wanted.cbegin(); it != wanted.cend(); ++it) {
        const dss::EmoteImages &store = it.value() ? m_gifs : m_emotes;
        if (m_requested.contains(it.key()) || store.contains(it.key()))
            continue;
        m_requested.insert(it.key());
        missing.insert(it.key(), it.value());
    }
    if (removed)
        *removed = gone;
    return missing;
}

bool OverlayChatImages::add(const QString &url, const QByteArray &bytes, bool gif)
{
    if (!m_requested.contains(url) || bytes.isEmpty())
        return false;
    return gif ? m_gifs.add(url, bytes, kGifLimits) : m_emotes.add(url, bytes, kEmoteLimits);
}

const QImage *OverlayChatImages::chatFrame(const QString &url, qint64 clockMs) const
{
    const QImage *frame = m_emotes.frame(url, clockMs);
    return frame ? frame : m_gifs.frame(url, clockMs);
}

bool OverlayChatImages::chatAnimated(const QString &url) const
{
    return m_emotes.frameCount(url) > 1 || m_gifs.frameCount(url) > 1;
}
