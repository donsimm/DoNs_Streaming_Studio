#include "colorareaview.h"

#include "backgroundview.h"

namespace dss {

QString colorAreaNowText(const std::optional<ColorVoteInfo> &vote, bool connected)
{
    // Die Farbfläche folgt immer dem Regler wie ein Hintergrund mit «Kanalpunkte» (Plan P17, 5.2);
    // dieselbe Rechnung hält die Wörter beider Seiten gleich.
    BackgroundProperties voteMode;
    voteMode.hueMode = HueMode::Vote;
    return backgroundNowText(voteMode, vote, connected);
}

ColorAreaPageView colorAreaPageView(const ColorAreaProperties &colorArea,
                                    const std::optional<ColorVoteInfo> &vote, bool connected)
{
    ColorAreaPageView v;
    v.nowText = colorAreaNowText(vote, connected);
    v.borderEnabled = colorArea.shape == ColorAreaShape::Frame;
    return v;
}

} // namespace dss
