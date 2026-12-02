#pragma once

#include "backgroundview.h"
#include "overlay.h"
#include "protocol.h"

#include <QString>

#include <optional>

// Ansichtslogik der Seite «Farbfläche» im Dock «Eigenschaften» (P17 F4, Checkliste
// docs/archiv/prompts/P17-quellen-checkliste.md), ohne Qt Widgets (CLAUDE.md Regel 9). Das Fenster
// setzt nur die Texte und Freigaben, die hier stehen. Seit V1 dazu die Zeilen «Farbe» und «Runde»
// (ohne «Fest») und der Hinweis zu fremden Belohnungen.

namespace dss {

// Zeile «Jetzt»: Farbe des Reglers mit denselben Wörtern wie backgroundNowText («Türkis, 195 °»,
// «Automatisch, 212 °», «noch keine Stimme»); ohne Verbindung oder ohne color_vote «–».
QString colorAreaNowText(const std::optional<ColorVoteInfo> &vote, bool connected, qint64 voteAgeMs = 0);

struct ColorAreaPageView
{
    QString nowText;
    QString hint;               // leer: kein Hinweis
    bool borderEnabled = false; // «Randbreite» nur beim Rahmen wirksam
    ReglerChoice choice = ReglerChoice::Points; // nie Fixed
    int cycleMinutes = kReglerCycleDefaultMinutes;
    bool cycleEnabled = false;  // «Runde» nur bei Automatisch
};

// settings und voteAgeMs seit V1 (wie backgroundPageView)
ColorAreaPageView colorAreaPageView(const ColorAreaProperties &colorArea,
                                    const std::optional<ColorVoteInfo> &vote, bool connected,
                                    const std::optional<SettingsInfo> &settings = {},
                                    qint64 voteAgeMs = 0);

} // namespace dss
