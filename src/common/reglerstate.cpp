#include "reglerstate.h"

#include "backgroundcolors.h"
#include "protocol.h"

#include <QElapsedTimer>

#include <algorithm>
#include <cmath>

namespace dss {

namespace {

qint64 monotonicMs()
{
    static QElapsedTimer timer;
    if (!timer.isValid())
        timer.start();
    return timer.elapsed();
}

} // namespace

QString reglerModeKey(ReglerMode mode)
{
    return mode == ReglerMode::Auto ? QStringLiteral("auto") : QStringLiteral("points");
}

std::optional<ReglerMode> reglerModeFromKey(const QString &key)
{
    if (key == QLatin1String("points"))
        return ReglerMode::Points;
    if (key == QLatin1String("auto"))
        return ReglerMode::Auto;
    return std::nullopt;
}

QString reglerModeIniKey(ReglerMode mode)
{
    return mode == ReglerMode::Auto ? QStringLiteral("automatisch") : QStringLiteral("kanalpunkte");
}

std::optional<ReglerMode> reglerModeFromIniKey(const QString &key)
{
    if (key == QLatin1String("kanalpunkte"))
        return ReglerMode::Points;
    if (key == QLatin1String("automatisch"))
        return ReglerMode::Auto;
    return std::nullopt;
}

double reglerHue(double anchorHue, qint64 elapsedMs, qint64 cycleMs)
{
    if (cycleMs <= 0)
        return normalizeHue(anchorHue);
    return normalizeHue(anchorHue + 360.0 * double(elapsedMs) / double(cycleMs));
}

double reglerStep(double hue)
{
    return std::floor(hue / kReglerStepDegrees) * kReglerStepDegrees;
}

double reglerOrbitPhase(double coreClockMs)
{
    double phase = std::fmod(coreClockMs, double(kOrbitMs));
    if (phase < 0)
        phase += kOrbitMs;
    phase /= kOrbitMs;
    return phase >= 1 ? 0 : phase;
}

ReglerState::ReglerState()
    : m_clock(monotonicMs)
{
}

void ReglerState::setClock(Clock clock)
{
    m_clock = std::move(clock);
}

qint64 ReglerState::now() const
{
    return m_clock();
}

void ReglerState::setVote(std::optional<double> hue, double fromHue, qint64 elapsedMs)
{
    m_voteHue = hue;
    m_voteFrom = fromHue;
    m_voteStart = m_clock() - std::max<qint64>(elapsedMs, 0);
}

void ReglerState::setMode(ReglerMode mode, double anchorHue, qint64 anchorElapsedMs, qint64 cycleMs)
{
    m_mode = mode;
    m_anchorHue = anchorHue;
    m_anchorStart = m_clock() - std::max<qint64>(anchorElapsedMs, 0);
    m_cycleMs = cycleMs;
}

void ReglerState::setCoreClock(qint64 clockMs)
{
    m_coreClock = clockMs;
    m_coreClockReceived = m_clock();
}

void ReglerState::setFromCore(const ColorVoteInfo &info)
{
    setVote(info.hue, info.fromHue, info.elapsedMs);
    setMode(info.mode, info.anchorHue.value_or(0), info.anchorElapsedMs, info.cycleMs);
    setCoreClock(info.clockMs);
}

std::optional<double> ReglerState::hue(qint64 now) const
{
    if (m_mode == ReglerMode::Auto)
        return reglerHue(m_anchorHue, now - m_anchorStart, m_cycleMs);
    if (!m_voteHue)
        return std::nullopt;
    return transitionHue(m_voteFrom, *m_voteHue, now - m_voteStart);
}

std::optional<double> ReglerState::stepHue(qint64 now) const
{
    const std::optional<double> h = hue(now);
    if (!h || m_mode != ReglerMode::Auto)
        return h;
    return reglerStep(*h);
}

double ReglerState::orbitPhase(qint64 now) const
{
    return reglerOrbitPhase(double(m_coreClock + (now - m_coreClockReceived)));
}

bool ReglerState::running(qint64 now) const
{
    if (m_mode == ReglerMode::Auto)
        return m_cycleMs > 0;
    // Gleicher Start und gleiches Ziel (erstes Ziel im Kern, colorcore.cpp): nichts läuft (P16 N2)
    return m_voteHue && hueDelta(m_voteFrom, *m_voteHue) != 0 && now - m_voteStart < kHueTransitionMs;
}

} // namespace dss
