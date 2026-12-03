#pragma once

#include <QString>
#include <QtGlobal>

#include <functional>
#include <optional>

// Gemeinsame Rechnung des Reglers für die Zeichner (P17 G3, Plan Abschnitt 3.4): Farbton im Modus
// «Kanalpunkte» (Übergang aus color_vote, P16), «Automatisch» (Durchlauf durch den Farbkreis,
// Plan 3.1) und «Fest» (P17b-1: fester Farbton, Übergang 4 s dorthin), Farbstufe und Phase des
// Lichtlaufs. Nur Qt Core (CLAUDE.md Regel 9). Die Seite rechnet
// dieselben Formeln in web/regler.js (K-06); tst_regler vergleicht beide.
//
// Alle Zeitpunkte sind Millisekunden der ersetzbaren monotonen Uhr (setClock). Die Setter merken
// sich den Empfang mit dieser Uhr; die Abfragen bekommen den Zeitpunkt now (meist now()). Ein
// Zustand gilt für alle Zeichner (im Editor hält ihn SourceRenderer).

namespace dss {

struct ColorVoteInfo;

enum class ReglerMode { Points, Auto, Fixed };

inline constexpr double kReglerStepDegrees = 0.5;  // Farbstufe im Modus «Automatisch» (Entscheid Lotse 4)
inline constexpr qint64 kOrbitMs = 6000;           // eine Runde des Lichtlaufs (Plan 5.3)
inline constexpr double kColorAreaDefaultHue = 195; // Farbfläche ohne Stimme und Durchlauf (Entscheid Lotse 8)

// P17 B1 (Plan 3.1): kern.ini [farbwahl] runde_min, eine Runde des Durchlaufs in Minuten (Entscheid
// Lotse 3). Der Durchlauf beginnt nach einem Neustart ohne gespeichertes Ziel bei kColorAreaDefaultHue.
inline constexpr int kReglerCycleMinMinutes = 1;
inline constexpr int kReglerCycleMaxMinutes = 10;
inline constexpr int kReglerCycleDefaultMinutes = 5;

// P17b-1: kern.ini [farbwahl] farbton, der feste Farbton im Modus «Fest» (0 bis 359,5 Grad in
// Schritten von kReglerStepDegrees, Standard kColorAreaDefaultHue)
inline constexpr double kReglerFixedHueMax = 359.5;
// Leer = gültig, sonst die Meldung auf Deutsch
QString validateReglerFixedHue(double hue);

// Modus in der Schnittstelle ("points", "auto", "fixed") und in kern.ini ("kanalpunkte",
// "automatisch", "fest")
QString reglerModeKey(ReglerMode mode);
std::optional<ReglerMode> reglerModeFromKey(const QString &key);
QString reglerModeIniKey(ReglerMode mode);
std::optional<ReglerMode> reglerModeFromIniKey(const QString &key);

// Durchlauf: normalize(anchorHue + 360 × elapsedMs / cycleMs), 0 bis unter 360. cycleMs ≤ 0: anchorHue.
double reglerHue(double anchorHue, qint64 elapsedMs, qint64 cycleMs);
// Farbstufe: floor(hue × 2) / 2
double reglerStep(double hue);
// Phase des Lichtlaufs 0 bis unter 1 aus der Uhr des Kerns (clock_ms plus Zeit seit Empfang)
double reglerOrbitPhase(double coreClockMs);

class ReglerState
{
public:
    using Clock = std::function<qint64()>;

    ReglerState();

    void setClock(Clock clock);
    qint64 now() const;

    // Stand der Abstimmung (color_vote): hue leer = keine Stimme. Der Übergang läuft von fromHue nach
    // hue und ist beim Aufruf elapsedMs alt.
    void setVote(std::optional<double> hue, double fromHue, qint64 elapsedMs);
    // Modus; bei Auto läuft der Durchlauf ab anchorHue, der Anker ist beim Aufruf anchorElapsedMs alt,
    // eine Runde dauert cycleMs. Bei Points zählen anchorHue, anchorElapsedMs und cycleMs nicht.
    void setMode(ReglerMode mode, double anchorHue = 0, qint64 anchorElapsedMs = 0, qint64 cycleMs = 0);
    // P17b-1: fester Farbton: Übergang von fromHue nach hue, beim Aufruf elapsedMs alt. Wirkt im
    // Modus Fixed und (P17b-3) im Modus Points ohne Stimme.
    void setFixed(double hue, double fromHue, qint64 elapsedMs);
    // Monotone Uhr des Kerns beim Senden (clock_ms), für den Lichtlauf
    void setCoreClock(qint64 clockMs);
    // P17 B1: alle Felder aus color_vote (Schnittstelle 26) auf einmal: setVote, setMode, setFixed,
    // setCoreClock
    void setFromCore(const ColorVoteInfo &info);

    ReglerMode mode() const { return m_mode; }
    // Farbton am Regler (stufenlos): Kanalpunkte aus dem Übergang, ohne Stimme wie Fest;
    // Automatisch aus dem Durchlauf; Fest aus dem Übergang zum festen Farbton
    double hue(qint64 now) const;
    // Farbton für Wellen, Glow und Farbflächen: im Modus «Automatisch» in Stufen von 0,5 Grad
    double stepHue(qint64 now) const;
    double orbitPhase(qint64 now) const;
    // Ein Übergang oder der Durchlauf läuft: der Farbton ändert sich mit der Zeit
    bool running(qint64 now) const;

private:
    // Der feste Farbton gilt: Fest, oder Kanalpunkte ohne Stimme (P17b-3)
    bool usesFixed() const;

    Clock m_clock;
    ReglerMode m_mode = ReglerMode::Points;

    std::optional<double> m_voteHue;
    double m_voteFrom = 0;
    qint64 m_voteStart = 0; // Zeitpunkt der Uhr, an dem der Übergang begann

    double m_anchorHue = 0;
    qint64 m_anchorStart = 0;
    qint64 m_cycleMs = 0;

    double m_fixedHue = kColorAreaDefaultHue;
    double m_fixedFrom = kColorAreaDefaultHue;
    qint64 m_fixedStart = 0;

    qint64 m_coreClock = 0;
    qint64 m_coreClockReceived = 0;
};

} // namespace dss
