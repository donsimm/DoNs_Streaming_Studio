#include "colorarearenderer.h"

#include "backgroundcolors.h"
#include "chatrenderer.h"

#include <QPaintDevice>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QTransform>

#include <algorithm>
#include <cmath>

// Quellen (ohne Netz gesammelt, Plan P17, Abschnitt «Quellen»):
//   QRadialGradient (Mitte, Radius, Stopps): https://doc.qt.io/qt-6/qradialgradient.html
//   QPainterPath::addRoundedRect, gerade-ungerade-Füllung: https://doc.qt.io/qt-6/qpainterpath.html
//   QPainter::CompositionMode (SourceIn, DestinationOut): https://doc.qt.io/qt-6/qpainter.html#CompositionMode-enum
//   Ecken eines Strichs wie im Canvas (lineJoin «miter»): https://doc.qt.io/qt-6/qt.html#PenJoinStyle-enum
//   P17 N2, Umformung bis zum Gerät und Pixelverhältnis (ohne Netz, nicht neu gelesen):
//   https://doc.qt.io/qt-6/qpainter.html#combinedTransform, https://doc.qt.io/qt-6/qtransform.html#determinant,
//   https://doc.qt.io/qt-6/qpaintdevice.html#devicePixelRatioF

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

int ColorAreaRenderer::lightSpriteCenter(double radius)
{
    return int(std::ceil(radius)) + 1;
}

const QImage &ColorAreaRenderer::lightSprite(const QColor &color, double radius, int subX, int subY) const
{
    // Ein Lichtpunkt bei Deckkraft 1 als Bild (P17 N2): radialer Verlauf, Stopps 1 / 0,45 / 0 bei
    // 0 / 0,4 / 1 (Plan 5.3). Je Punkt mit eigener Deckkraft als Verlauf gezeichnet kostete es auch
    // verkleinert rund 2,5 ms je Rahmen und Bild (vermutlich je Deckkraft eine neue Farbtabelle des
    // Verlaufs; nur gemessen, Quelltext von Qt nicht gelesen), so 0,4 ms. QPainter setzt Bilder ohne
    // Umformung auf ganze Pixel (gemessen), darum je Bruchteil der Lage (kLightSub Stufen je Achse)
    // ein eigenes Bild.
    if (m_lightSpriteColor != color.rgba() || m_lightSpriteRadius != radius) {
        for (QImage &sprite : m_lightSprites)
            sprite = QImage();
        m_lightSpriteColor = color.rgba();
        m_lightSpriteRadius = radius;
    }
    QImage &sprite = m_lightSprites[size_t(subY * kLightSub + subX)];
    if (sprite.isNull()) {
        const int c = lightSpriteCenter(radius);
        sprite = transparentImage(QSize(2 * c + 1, 2 * c + 1));
        QPainter p(&sprite);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        const QPointF center(c + double(subX) / kLightSub, c + double(subY) / kLightSub);
        QColor mid = color;
        mid.setAlphaF(0.45f);
        QColor end = color;
        end.setAlphaF(0);
        QRadialGradient gradient(center, radius);
        gradient.setColorAt(0, color);
        gradient.setColorAt(0.4, mid);
        gradient.setColorAt(1, end);
        p.setBrush(gradient);
        p.drawEllipse(center, radius, radius);
    }
    return sprite;
}

void ColorAreaRenderer::drawLights(QPainter *painter, const dss::ColorAreaGeometry &g,
                                   const QPainterPath &opening, const QColor &color) const
{
    const QList<dss::ColorAreaLight> lights = dss::colorAreaLights(g, m_regler->orbitPhase(m_regler->now()));
    if (lights.isEmpty())
        return;
    // Ebene nur im Bereich der Lichtpunkte und in Gerätepixeln (P17 N2): In der Leinwand des Editors
    // (verkleinert) kostet sie so einen Bruchteil; bei Massstab 1 liegt sie im Raster des Overlays wie
    // vorher. Vorher eine Ebene in Grösse des Kastens plus Rand je Bild (12,5 ms je Rahmen).
    QRectF bounds;
    for (const dss::ColorAreaLight &light : lights)
        bounds |= QRectF(light.x - light.radius, light.y - light.radius, 2 * light.radius, 2 * light.radius);
    const QTransform transform = painter->combinedTransform();
    QPaintDevice *device = painter->device();
    const QRect area = transform.mapRect(bounds).toAlignedRect() & QRect(0, 0, device->width(), device->height());
    if (area.isEmpty())
        return;
    const qreal ratio = device->devicePixelRatioF();
    const QSize pixels(int(std::ceil(area.width() * ratio)), int(std::ceil(area.height() * ratio)));
    // Ebene wächst nur, genutzt wird die Ecke oben links in Grösse pixels
    if (m_lightLayer.width() < pixels.width() || m_lightLayer.height() < pixels.height())
        m_lightLayer = QImage(std::max(m_lightLayer.width(), pixels.width()),
                              std::max(m_lightLayer.height(), pixels.height()), QImage::Format_ARGB32_Premultiplied);
    // Massstab der Umformung (gleich in beiden Achsen: Leinwand, Drehung, Spiegeln)
    const double scale = std::sqrt(std::abs(transform.determinant())) * ratio;
    {
        QPainter p(&m_lightLayer);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(QRect(QPoint(0, 0), pixels), Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.setClipRect(QRect(QPoint(0, 0), pixels));
        p.setRenderHint(QPainter::Antialiasing);
        // Mitte jedes Lichtpunkts in Pixeln der Ebene, auf 1/kLightSub Pixel gerundet; der Punkt ist
        // rund, Drehen und Spiegeln ändern ihn nicht
        QTransform toLayer = transform;
        toLayer *= QTransform::fromTranslate(-area.left(), -area.top());
        toLayer *= QTransform::fromScale(ratio, ratio);
        for (const dss::ColorAreaLight &light : lights) {
            const double radius = light.radius * scale;
            const QPointF center = toLayer.map(QPointF(light.x, light.y));
            const int qx = int(std::lround(center.x() * kLightSub));
            const int qy = int(std::lround(center.y() * kLightSub));
            const int ix = int(std::floor(double(qx) / kLightSub));
            const int iy = int(std::floor(double(qy) / kLightSub));
            const int c = lightSpriteCenter(radius);
            p.setOpacity(light.opacity);
            p.drawImage(QPoint(ix - c, iy - c),
                        lightSprite(color, radius, qx - ix * kLightSub, qy - iy * kLightSub));
        }
        if (!opening.isEmpty()) {
            p.setTransform(toLayer);
            p.setOpacity(1);
            p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
            p.fillPath(opening, Qt::black);
        }
    }
    painter->save();
    painter->resetTransform();
    painter->drawImage(QRectF(area), m_lightLayer, QRectF(QPointF(0, 0), QSizeF(pixels)));
    painter->restore();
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
