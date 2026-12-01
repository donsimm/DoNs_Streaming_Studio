#include "backgroundview.h"

#include "colorvote.h"

#include <QDir>
#include <QStringList>

#include <cmath>

namespace dss {

QString nearestVoteColorName(double hue)
{
    VoteColor best = kVoteColors.front();
    double bestDistance = 360;
    for (VoteColor c : kVoteColors) {
        // Abstand auf dem Farbkreis, 0 bis 180
        const double d = std::abs(std::remainder(hue - voteColorHue(c), 360.0));
        if (d < bestDistance) {
            bestDistance = d;
            best = c;
        }
    }
    return voteColorName(best);
}

QString backgroundNowText(const BackgroundProperties &background,
                          const std::optional<ColorVoteInfo> &vote, bool connected)
{
    if (background.hueMode == HueMode::Fixed)
        return QStringLiteral("fest");
    if (!connected || !vote)
        return QStringLiteral("–");
    if (!vote->hue)
        return QStringLiteral("noch keine Stimme");
    const int degrees = int(std::lround(*vote->hue)) % 360;
    return QStringLiteral("%1, %2 °").arg(nearestVoteColorName(*vote->hue)).arg(degrees);
}

QString backgroundFilesHint(const std::optional<BackgroundFilesInfo> &files, const QString &dir)
{
    if (!files)
        return {};
    QString shownDir = QDir::cleanPath(dir);
    const QString home = QDir::cleanPath(QDir::homePath());
    if (shownDir == home || shownDir.startsWith(home + QLatin1Char('/')))
        shownDir = QLatin1Char('~') + shownDir.mid(home.size());
    QStringList missing;
    QStringList lines;
    for (BackgroundFileKind kind : kBackgroundFileKinds) {
        const BackgroundFileInfo &f = files->at(kind);
        if (!f.present)
            missing << backgroundFileName(kind);
        else if (!f.error.isEmpty())
            lines << f.error;
    }
    if (!missing.isEmpty())
        lines.prepend(QStringLiteral("Bilder fehlen: %1 in %2/")
                          .arg(missing.join(QStringLiteral(", ")), shownDir));
    return lines.join(QLatin1Char('\n'));
}

BackgroundPageView backgroundPageView(const BackgroundProperties &background,
                                      const std::optional<ColorVoteInfo> &vote,
                                      const std::optional<BackgroundFilesInfo> &files,
                                      bool connected, const QString &dir)
{
    BackgroundPageView v;
    v.nowText = backgroundNowText(background, vote, connected);
    v.hint = connected ? backgroundFilesHint(files, dir) : QString();
    if (background.hueMode == HueMode::Vote)
        v.hueToolTip = QStringLiteral("Farbton, solange niemand gewählt hat");
    v.barHeightEnabled = background.bar;
    return v;
}

} // namespace dss
