#include "colorareaview.h"

namespace dss {

QString colorAreaNowText(const std::optional<ColorVoteInfo> &vote, bool connected, qint64 voteAgeMs)
{
    // Die Farbfläche folgt immer dem Regler wie ein Hintergrund (Plan P17, 5.2); dieselbe Rechnung
    // hält die Wörter beider Seiten gleich.
    return backgroundNowText(vote, connected, voteAgeMs);
}

ColorAreaPageView colorAreaPageView(const ColorAreaProperties &colorArea,
                                    const std::optional<ColorVoteInfo> &vote, bool connected,
                                    const std::optional<SettingsInfo> &settings, qint64 voteAgeMs)
{
    ColorAreaPageView v;
    v.nowText = colorAreaNowText(vote, connected, voteAgeMs);
    v.hint = reglerRewardsHint(vote, connected);
    v.borderEnabled = colorArea.shape == ColorAreaShape::Frame;
    v.choice = shownReglerChoice(settings, vote);
    v.cycleMinutes = shownReglerCycle(settings);
    v.cycleEnabled = v.choice == ReglerChoice::Auto;
    // P17b-3: «Farbton» ist der feste Farbton des Kerns wie im Hintergrund, grau nur bei Automatisch
    v.hueEnabled = v.choice != ReglerChoice::Auto;
    v.hue = shownReglerFixedHue(settings, vote);
    v.hueToolTip = reglerHueToolTip(v.choice);
    return v;
}

} // namespace dss
