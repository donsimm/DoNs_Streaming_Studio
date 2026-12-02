#pragma once

#include "overlay.h"
#include "protocol.h"

#include <QString>

#include <optional>

// Ansichtslogik der Seite «Farbfläche» im Dock «Eigenschaften» (P17 F4, Checkliste
// docs/archiv/prompts/P17-quellen-checkliste.md), ohne Qt Widgets (CLAUDE.md Regel 9). Das Fenster
// setzt nur die Texte und Freigaben, die hier stehen. Die Zeilen «Regler» (Farbe, Runde) und der
// Hinweis zu fremden Belohnungen kommen in V1.

namespace dss {

// Zeile «Jetzt»: Farbe des Reglers mit denselben Wörtern wie backgroundNowText («Türkis, 195 °»,
// «noch keine Stimme»); ohne Verbindung oder ohne color_vote «–».
QString colorAreaNowText(const std::optional<ColorVoteInfo> &vote, bool connected);

struct ColorAreaPageView
{
    QString nowText;
    bool borderEnabled = false; // «Randbreite» nur beim Rahmen wirksam
};

ColorAreaPageView colorAreaPageView(const ColorAreaProperties &colorArea,
                                    const std::optional<ColorVoteInfo> &vote, bool connected);

} // namespace dss
