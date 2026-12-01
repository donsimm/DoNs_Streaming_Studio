#pragma once

#include "chatrenderer.h"
#include "emoteimages.h"

#include <QElapsedTimer>
#include <QMap>
#include <QSet>
#include <QString>

// P16 A6: Bilder der Quelle «Chat» im Editor (Plan 4.5). Lädt nicht selbst: Das Fenster holt die
// Bytes mit seinem EmoteLoader über die echte Adresse aus overlay_chat, dekodiert wird mit
// dss::EmoteImages in der Grösse der Datei (der Zeichner skaliert auf die Zeile der Quelle). Eigene
// Speicher, getrennt von denen des Reiters «Chat-Bot» (dort 28 bzw. 112 px hoch). GIFs bleiben nur
// im Arbeitsspeicher und nur, solange eine Nachricht sie zeigt (Giphy, P14 Emotes em-9).
class OverlayChatImages final : public ChatImageSource
{
public:
    // Adressen aus wanted (true = GIF), die noch fehlen und noch nicht bestellt sind; gelten danach
    // als bestellt. GIFs, die wanted nicht mehr nennt, fallen aus dem Speicher; true in *removed,
    // wenn eines wegfiel (dann ChatRenderer::imagesChanged).
    QMap<QString, bool> takeMissing(const QMap<QString, bool> &wanted, bool *removed = nullptr);
    // Bytes vom Loader; false, wenn die Adresse nicht bestellt war oder das Bild nicht lesbar ist.
    bool add(const QString &url, const QByteArray &bytes, bool gif);

    const QImage *chatFrame(const QString &url, qint64 clockMs) const override;
    bool chatAnimated(const QString &url) const override;

private:
    dss::EmoteImages m_emotes;
    dss::EmoteImages m_gifs;
    QSet<QString> m_requested;
};
