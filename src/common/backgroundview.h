#pragma once

#include "backgroundfiles.h"
#include "overlay.h"
#include "protocol.h"
#include "reglerstate.h"

#include <QString>

#include <optional>

// Ansichtslogik der Seite «Hintergrund» im Dock «Eigenschaften» (P16 B7, Checkliste
// docs/archiv/prompts/P16-quellen-checkliste.md), ohne Qt Widgets (CLAUDE.md Regel 9). Das Fenster
// setzt nur die Texte und Freigaben, die hier stehen.

namespace dss {

// Name der nächsten der sechs Farben auf dem Farbkreis (colorvote.h), z. B. 180 → «Türkis»; bei
// gleichem Abstand die frühere in der Liste.
QString nearestVoteColorName(double hue);

// Zeile «Jetzt»: im Durchlauf «Automatisch, 212 °» mit dem Farbton voteAgeMs nach dem Empfang von
// color_vote; im Modus «Fest» des Reglers (P17b-1) «Fest, Türkis, 195 °» mit dem festen Farbton;
// sonst «Türkis, 195 °» aus dem Ziel der Abstimmung bzw. «noch keine Stimme». Ohne Verbindung oder
// ohne color_vote «–».
QString backgroundNowText(const std::optional<ColorVoteInfo> &vote, bool connected, qint64 voteAgeMs = 0);

// P17 V1: Zeilen «Farbe» und «Runde» in den Bereichen «Hintergrund» und «Farbfläche» (Checkliste
// docs/archiv/prompts/P17-quellen-checkliste.md). Kanalpunkte, Automatisch und seit P17b-2 Fest
// gelten für den Regler aller Quellen (update_settings). P17b-3: keine Einstellung je Quelle mehr
// (Entscheid Nutzer, 03.12.2026).
enum class ReglerChoice { Points, Auto, Fixed };
// Modus des Reglers aus settings, ohne settings aus color_vote, sonst Kanalpunkte
ReglerMode shownReglerMode(const std::optional<SettingsInfo> &settings,
                           const std::optional<ColorVoteInfo> &vote);
// Auswahl «Farbe» aus shownReglerMode
ReglerChoice shownReglerChoice(const std::optional<SettingsInfo> &settings,
                               const std::optional<ColorVoteInfo> &vote);
// Runde in Minuten aus settings, sonst der Standard
int shownReglerCycle(const std::optional<SettingsInfo> &settings);
// P17b-2: fester Farbton des Kerns aus settings, ohne settings aus color_vote, sonst der Standard
double shownReglerFixedHue(const std::optional<SettingsInfo> &settings,
                           const std::optional<ColorVoteInfo> &vote);
// Hinweis, solange der Durchlauf läuft oder der Regler fest steht (P17b-1) und Belohnungen fremd
// sind (lassen sich nicht pausieren, Plan P17 3.2); sonst leer.
QString reglerRewardsHint(const std::optional<ColorVoteInfo> &vote, bool connected);
// Tooltip der Auswahl «Farbe»
QString reglerChoiceToolTip();
// P17b-2, P17b-3: Tooltip von «Farbton» je Modus (Fest, Kanalpunkte, Automatisch) und nach der
// Auswahl
QString reglerFixedHueToolTip();
QString reglerPointsHueToolTip();
QString reglerAutoHueToolTip();
QString reglerHueToolTip(ReglerChoice choice);
// Tooltip von «Runde» (P17 N1)
QString reglerCycleToolTip();

// Hinweis zu den Bildern des Nutzers: fehlende Dateien mit dem Ordner (Heimordner als «~»),
// ungültige Dateien mit ihrer Meldung, je eine Zeile. Leer, wenn alle gültig oder der Stand
// unbekannt ist.
QString backgroundFilesHint(const std::optional<BackgroundFilesInfo> &files, const QString &dir);

struct BackgroundPageView
{
    QString nowText;
    QString hint;            // leer: kein Hinweis
    QString hueToolTip;      // je Modus (reglerHueToolTip)
    bool barHeightEnabled = false; // «Höhe der Leiste» nur mit Leiste
    // P17 V1: Auswahl «Farbe» (Modus des Reglers), «Runde» nur bei Automatisch frei, «Farbton» bei
    // Automatisch grau
    ReglerChoice choice = ReglerChoice::Points;
    int cycleMinutes = kReglerCycleDefaultMinutes;
    bool cycleEnabled = false;
    bool hueEnabled = true;
    // P17b-3: «Farbton» zeigt immer den festen Farbton des Kerns (halbe Grad, update_settings)
    double hue = kColorAreaDefaultHue;
};

// settings und voteAgeMs seit P17 V1 (Auswahl «Farbe», «Runde», «Jetzt» im Durchlauf)
BackgroundPageView backgroundPageView(const BackgroundProperties &background,
                                      const std::optional<ColorVoteInfo> &vote,
                                      const std::optional<BackgroundFilesInfo> &files,
                                      bool connected, const QString &dir,
                                      const std::optional<SettingsInfo> &settings = {},
                                      qint64 voteAgeMs = 0);

// P16 B8: Bereich «Farbwahl mit Kanalpunkten» im Dialog «Einstellungen» (Checkliste
// docs/archiv/prompts/P16-einstellungen-checkliste.md). state ist der Wert für #hintLabel[state=…]:
// leer = grau, «normal», «warning», «error».
struct ColorVoteSettingsView
{
    bool sectionEnabled = false; // Verbindung und Twitch im Kern; sonst bleibt der Bereich grau
    QString rewardsText;         // «nicht angelegt», «6 angelegt», …
    QString rewardsState;
    bool createEnabled = false;  // «Auf Twitch anlegen …»
    QString createToolTip;
    QString pointsText;          // «noch keine Stimme», «Türkis 900 · Rot 120»
    QString pointsState;
    bool resetEnabled = false;   // «Zurücksetzen …»
    QString resetToolTip;
};
ColorVoteSettingsView colorVoteSettingsView(const std::optional<ColorVoteInfo> &vote,
                                            const std::optional<TwitchStatusInfo> &twitch, bool connected);
// Stand der Abstimmung, stärkste Farbe zuerst (bei Gleichstand in der Reihenfolge der Farben),
// nur Farben mit Punkten; ohne Punkte «noch keine Stimme».
QString colorVotePointsText(const ColorVoteInfo &vote);
// Rückfragen der beiden Knöpfe; cost aus den Einstellungen des Kerns.
QString colorRewardsCreateQuestion(const ColorVoteInfo &vote, int cost);
QString colorVoteResetQuestion();

} // namespace dss
