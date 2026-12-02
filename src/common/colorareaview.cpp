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
    v.choice = shownReglerMode(settings, vote) == ReglerMode::Auto ? ReglerChoice::Auto : ReglerChoice::Points;
    v.cycleMinutes = shownReglerCycle(settings);
    v.cycleEnabled = v.choice == ReglerChoice::Auto;
    return v;
}

} // namespace dss
