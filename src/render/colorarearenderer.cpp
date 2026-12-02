#include "colorarearenderer.h"

#include "backgroundcolors.h"
#include "chatrenderer.h"

#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>

#include <algorithm>

// Quellen (ohne Netz gesammelt, Plan P17, Abschnitt «Quellen»):
//   QRadialGradient (Mitte, Radius, Stopps): https://doc.qt.io/qt-6/qradialgradient.html
//   QPainterPath::addRoundedRect, gerade-ungerade-Füllung: https://doc.qt.io/qt-6/qpainterpath.html
//   QPainter::CompositionMode (SourceIn, DestinationOut): https://doc.qt.io/qt-6/qpainter.html#CompositionMode-enum
//   Ecken eines Strichs wie im Canvas (lineJoin «miter»): https://doc.qt.io/qt-6/qt.html#PenJoinStyle-enum

namespace {

QColor toQColor(const dss::Srgb &c)
{
    return QColor::fromRgbF(float(std::clamp(c.r, 0.0, 1.0)), float(std::clamp(c.g, 0.0, 1.0)),
                            float(std::clamp(c.b, 0.0, 1.0)));
}

QPainterPath roundedPath(const dss::RoundedBox &box, double offset = 0)
{
    QPainterPath path;
    if (!box.isEmpty())
        path.addRoundedRect(box.x + offset, box.y + offset, box.width, box.height, box.radius,
                            box.radius);
    return path;
}

QImage transparentImage(const QSize &size)
{
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    return image;
}

// Öffnung des Rahmens in image entfernen (Glow und Lichtlauf lassen sie frei, Plan 5.3)
void clearOpening(QImage *image, const QPainterPath &opening)
{
    if (opening.isEmpty())
        return;
    QPainter p(image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    p.fillPath(opening, Qt::black);
}

} // namespace

ColorAreaRenderer::ColorAreaRenderer(QObject *parent)
    : QObject(parent)
{
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &ColorAreaRenderer::onTick);
}

void ColorAreaRenderer::setRegler(dss::ReglerState *regler)
{
    m_regler = regler ? regler : &m_ownRegler;
    emit changed();
}

double ColorAreaRenderer::currentHue() const
{
    return m_regler->stepHue(m_regler->now()).value_or(dss::kColorAreaDefaultHue);
}

QColor ColorAreaRenderer::areaColor(double hue)
{
    return toQColor(dss::barColor(hue));
}

QColor ColorAreaRenderer::lightColor(double hue)
{
    return toQColor(dss::gamutMapToSrgb({kLightLightness, kLightChroma, hue}));
}

const QImage &ColorAreaRenderer::glowImage(const dss::Source &source,
                                           const dss::ColorAreaGeometry &g,
                                           const QColor &color) const
{
    // Masken gelöschter Quellen nicht ewig halten: nur wenige Quellen gleichzeitig
    constexpr int kMaxEntries = 8;
    if (!m_glows.contains(source.id) && m_glows.size() >= kMaxEntries)
        m_glows.clear();
    Glow &glow = m_glows[source.id];
    const int m = dss::kColorAreaGlowMargin;
    const QSize size(source.width + 2 * m, source.height + 2 * m);
    if (glow.mask.isNull() || glow.size != size || glow.colorArea.shape != source.colorArea.shape
        || glow.colorArea.border != source.colorArea.border
        || glow.colorArea.radius != source.colorArea.radius) {
        QImage stroke = transparentImage(size);
        {
            QPainter p(&stroke);
            p.setRenderHint(QPainter::Antialiasing);
            QPen pen(Qt::white, g.border);
            pen.setJoinStyle(Qt::MiterJoin);
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            p.drawPath(roundedPath(g.line, m));
        }
        glow.mask = dss::chatShadow(stroke, dss::kColorAreaGlowSigma, dss::kColorAreaGlowOpacity);
        if (g.hasOpening)
            clearOpening(&glow.mask, roundedPath(g.opening, m));
        glow.size = size;
        glow.colorArea = source.colorArea;
        glow.colored = QImage();
    }
    if (glow.colored.isNull() || glow.color != color.rgba()) {
        glow.colored = glow.mask.copy();
        QPainter p(&glow.colored);
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(glow.colored.rect(), color);
        glow.color = color.rgba();
    }
    return glow.colored;
}

void ColorAreaRenderer::drawLights(QPainter *painter, const dss::ColorAreaGeometry &g,
                                   const QPainterPath &opening, const QColor &color) const
{
    const QList<dss::ColorAreaLight> lights = dss::colorAreaLights(g, m_regler->orbitPhase(m_regler->now()));
    if (lights.isEmpty())
        return;
    const int m = dss::kColorAreaGlowMargin;
    const QSize size(int(g.outer.width) + 2 * m, int(g.outer.height) + 2 * m);
    if (m_lightLayer.size() != size)
        m_lightLayer = QImage(size, QImage::Format_ARGB32_Premultiplied);
    m_lightLayer.fill(Qt::transparent);
    {
        QPainter p(&m_lightLayer);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.translate(m, m);
        QColor mid = color;
        mid.setAlphaF(0.45f);
        QColor end = color;
        end.setAlphaF(0);
        for (const dss::ColorAreaLight &light : lights) {
            const QPointF center(light.x, light.y);
            QRadialGradient gradient(center, light.radius);
            gradient.setColorAt(0, color);
            gradient.setColorAt(0.4, mid);
            gradient.setColorAt(1, end);
            p.setOpacity(light.opacity);
            p.setBrush(gradient);
            p.drawEllipse(center, light.radius, light.radius);
        }
    }
    clearOpening(&m_lightLayer, opening.translated(m, m));
    painter->drawImage(QPointF(-m, -m), m_lightLayer);
}

void ColorAreaRenderer::paint(QPainter *painter, const dss::Source &source) const
{
    const dss::ColorAreaProperties &area = source.colorArea;
    const dss::ColorAreaGeometry g =
        dss::colorAreaGeometry(source.width, source.height, area.shape, area.border, area.radius);
    const double hue = currentHue();
    m_drawnHue = hue;
    if (!g.outer.isEmpty()) {
        const QPainterPath opening = g.hasOpening ? roundedPath(g.opening) : QPainterPath();
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        if (area.glow)
            painter->drawImage(QPointF(-dss::kColorAreaGlowMargin, -dss::kColorAreaGlowMargin),
                               glowImage(source, g, areaColor(hue)));
        QPainterPath shape = roundedPath(g.outer);
        shape.addPath(opening);
        shape.setFillRule(Qt::OddEvenFill);
        painter->fillPath(shape, areaColor(hue));
        if (area.glow)
            drawLights(painter, g, opening, lightColor(hue));
        painter->restore();
        m_glowDrawn = m_glowDrawn || area.glow;
    }
    if ((m_glowDrawn || m_regler->running(m_regler->now())) && !m_timer.isActive())
        m_timer.start(kFrameMs);
}

void ColorAreaRenderer::onTick()
{
    // Mit Glow jedes Bild; ohne Glow nur bei neuer Farbstufe (Plan 5.3). Das nächste paint stellt
    // den Takt wieder; ohne paint (Leinwand verdeckt, Quelle weg) bleibt er stehen.
    const bool glow = m_glowDrawn;
    m_glowDrawn = false;
    if (glow || currentHue() != m_drawnHue) {
        emit changed();
        return;
    }
    if (m_regler->running(m_regler->now()))
        m_timer.start(kFrameMs);
}
