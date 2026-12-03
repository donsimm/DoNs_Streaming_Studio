#include "colorareaview.h"

namespace dss {

QString colorAreaNowText(const std::optional<ColorVoteInfo> &vote, bool connected, qint64 voteAgeMs)
{
    // Die Farbfläche folgt immer dem Regler wie ein Hintergrund mit «Kanalpunkte» (Plan P17, 5.2);
    // dieselbe Rechnung hält die Wörter beider Seiten gleich.
    BackgroundProperties voteMode;
    voteMode.hueMode = HueMode::Vote;
    return backgroundNowText(voteMode, vote, connected, voteAgeMs);
}

ColorAreaPageView colorAreaPageView(const ColorAreaProperties &colorArea,
                                    const std::optional<ColorVoteInfo> &vote, bool connected,
                                    const std::optional<SettingsInfo> &settings, qint64 voteAgeMs)
{
    ColorAreaPageView v;
    v.nowText = colorAreaNowText(vote, connected, voteAgeMs);
    v.hint = reglerRewardsHint(vote, connected);
    v.borderEnabled = colorArea.shape == ColorAreaShape::Frame;
    switch (shownReglerMode(settings, vote)) {
    case ReglerMode::Auto: v.choice = ReglerChoice::Auto; break;
    case ReglerMode::Fixed: v.choice = ReglerChoice::Fixed; break;
    case ReglerMode::Points: v.choice = ReglerChoice::Points; break;
    }
    v.cycleMinutes = shownReglerCycle(settings);
    v.cycleEnabled = v.choice == ReglerChoice::Auto;
    // P17b-2: «Farbton» ist immer der feste Farbton des Kerns, frei nur bei Fest
    v.hueEnabled = v.choice == ReglerChoice::Fixed;
    v.hue = shownReglerFixedHue(settings, vote);
    v.hueToolTip = v.hueEnabled ? reglerFixedHueToolTip() : QStringLiteral("Farbton gilt nur im Modus Fest");
    return v;
}

} // namespace dss
