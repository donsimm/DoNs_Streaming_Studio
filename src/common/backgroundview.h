#pragma once

#include "backgroundfiles.h"
#include "overlay.h"
#include "protocol.h"

#include <QString>

#include <optional>

// Ansichtslogik der Seite «Hintergrund» im Dock «Eigenschaften» (P16 B7, Checkliste
// docs/archiv/prompts/P16-quellen-checkliste.md), ohne Qt Widgets (CLAUDE.md Regel 9). Das Fenster
// setzt nur die Texte und Freigaben, die hier stehen.

namespace dss {

// Name der nächsten der sechs Farben auf dem Farbkreis (colorvote.h), z. B. 180 → «Türkis»; bei
// gleichem Abstand die frühere in der Liste.
QString nearestVoteColorName(double hue);

// Zeile «Jetzt»: «fest» bei HueMode::Fixed; sonst «Türkis, 195 °» aus dem Ziel der Abstimmung bzw.
// «noch keine Stimme». Ohne Verbindung oder ohne color_vote «–».
QString backgroundNowText(const BackgroundProperties &background,
                          const std::optional<ColorVoteInfo> &vote, bool connected);

// Hinweis zu den Bildern des Nutzers: fehlende Dateien mit dem Ordner (Heimordner als «~»),
// ungültige Dateien mit ihrer Meldung, je eine Zeile. Leer, wenn alle gültig oder der Stand
// unbekannt ist.
QString backgroundFilesHint(const std::optional<BackgroundFilesInfo> &files, const QString &dir);

struct BackgroundPageView
{
    QString nowText;
    QString hint;            // leer: kein Hinweis
    QString hueToolTip;      // bei Kanalpunkte: Farbton gilt nur, solange niemand gewählt hat
    bool barHeightEnabled = false; // «Höhe der Leiste» nur mit Leiste
};

BackgroundPageView backgroundPageView(const BackgroundProperties &background,
                                      const std::optional<ColorVoteInfo> &vote,
                                      const std::optional<BackgroundFilesInfo> &files,
                                      bool connected, const QString &dir);

} // namespace dss
