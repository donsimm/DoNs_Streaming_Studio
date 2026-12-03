#include "backgroundrenderer.h"

#include "backgroundcolors.h"
#include "coreclient.h"

#include <QColor>
#include <QDir>
#include <QImageReader>
#include <QLinearGradient>
#include <QPaintDevice>
#include <QPainter>
#include <QTransform>

#include <algorithm>
#include <cmath>
#include <vector>

// Quellen zu den Mischmodi und Masken (ohne Netz gesammelt, build/vorlage-p16/recherche-apis.md):
//   Mischformeln overlay, hard-light, screen und Deckkraft: https://www.w3.org/TR/compositing-1/
//   QPainter::CompositionMode (Overlay, HardLight, Screen, DestinationIn nach SVG Compositing):
//   https://doc.qt.io/qt-6/qpainter.html#CompositionMode-enum
//   Verlaufswinkel von linear-gradient(60deg, …) und Länge der Verlaufslinie:
//   https://www.w3.org/TR/css-images-3/#linear-gradients
//   background-size / mask-size «cover»: https://www.w3.org/TR/css-backgrounds-3/#background-size
//   Unschärfe eines Schattens = Gauss mit Standardabweichung der halben Unschärfe:
//   https://html.spec.whatwg.org/multipage/canvas.html#shadows

namespace {

QColor toQColor(const dss::Srgb &c)
{
    return QColor::fromRgbF(float(std::clamp(c.r, 0.0, 1.0)), float(std::clamp(c.g, 0.0, 1.0)),
                            float(std::clamp(c.b, 0.0, 1.0)));
}

QSize boxSize(const dss::Source &source)
{
    return {std::max(source.width, 1), std::max(source.height, 1)};
}

// «cover»: kleinster Massstab, der den Kasten füllt, mittig (center / cover)
QRectF coverRect(const QSize &image, const QSize &box)
{
    const double scale = std::max(double(box.width()) / image.width(),
                                  double(box.height()) / image.height());
    const double w = image.width() * scale;
    const double h = image.height() * scale;
    return {(box.width() - w) / 2.0, (box.height() - h) / 2.0, w, h};
}

QImage coverImage(const QImage &source, const QSize &box, const QColor &fill)
{
    QImage out(box, QImage::Format_ARGB32_Premultiplied);
    out.fill(fill);
    if (!source.isNull()) {
        QPainter p(&out);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(coverRect(source.size(), box), source);
    }
    return out;
}

// CSS linear-gradient(60deg, …): 0deg zeigt nach oben, Winkel im Uhrzeigersinn; die Verlaufslinie
// geht durch die Mitte und ist |W sin a| + |H cos a| lang.
QLinearGradient layerGradient(const QSize &box, const QList<dss::ColorStop> &stops)
{
    const double a = dss::kLayerGradientAngle * M_PI / 180.0;
    const QPointF dir(std::sin(a), -std::cos(a));
    const double length = std::abs(box.width() * std::sin(a)) + std::abs(box.height() * std::cos(a));
    const QPointF center(box.width() / 2.0, box.height() / 2.0);
    QLinearGradient gradient(center - dir * (length / 2), center + dir * (length / 2));
    for (const dss::ColorStop &stop : stops)
        gradient.setColorAt(stop.position, toQColor(stop.color));
    return gradient;
}

// Eine Schicht: Verlauf durch die Maske beschnitten, mit Mischmodus und Deckkraft über target.
void drawLayer(QImage *target, const QImage &mask, dss::BackgroundLayer layer, double hue,
               const dss::BackgroundProperties &background, QPainter::CompositionMode mode)
{
    const double opacity = dss::layerOpacity(layer, background.saturation, background.glow);
    if (opacity <= 0 || mask.isNull())
        return;
    QImage colored(target->size(), QImage::Format_ARGB32_Premultiplied);
    {
        QPainter p(&colored);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(colored.rect(), layerGradient(colored.size(),
                                                 dss::layerStops(layer, hue, background.saturation)));
        p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        p.drawImage(0, 0, mask);
    }
    QPainter p(target);
    p.setCompositionMode(mode);
    p.setOpacity(opacity);
    p.drawImage(0, 0, colored);
}

// Gauss-Unschärfe auf dem Alpha eines schwarzen Bilds (getrennt waagrecht und senkrecht)
void blurAlpha(QImage *image, double sigma)
{
    if (sigma <= 0)
        return;
    const int radius = int(std::ceil(3 * sigma));
    std::vector<double> kernel(2 * radius + 1);
    double sum = 0;
    for (int i = -radius; i <= radius; ++i)
        sum += kernel[i + radius] = std::exp(-(i * i) / (2 * sigma * sigma));
    for (double &k : kernel)
        k /= sum;

    const int w = image->width();
    const int h = image->height();
    std::vector<double> alpha(size_t(w) * h);
    std::vector<double> temp(alpha.size());
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image->constScanLine(y));
        for (int x = 0; x < w; ++x)
            alpha[size_t(y) * w + x] = qAlpha(line[x]);
    }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            double v = 0;
            for (int i = -radius; i <= radius; ++i) {
                const int xx = x + i;
                if (xx >= 0 && xx < w)
                    v += kernel[i + radius] * alpha[size_t(y) * w + xx];
            }
            temp[size_t(y) * w + x] = v;
        }
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(image->scanLine(y));
        for (int x = 0; x < w; ++x) {
            double v = 0;
            for (int i = -radius; i <= radius; ++i) {
                const int yy = y + i;
                if (yy >= 0 && yy < h)
                    v += kernel[i + radius] * temp[size_t(yy) * w + x];
            }
            line[x] = qRgba(0, 0, 0, std::clamp(int(std::lround(v)), 0, 255));
        }
    }
}

QImage loadImage(const QString &path)
{
    QImageReader reader(path);
    reader.setAutoTransform(true); // Ausrichtung aus EXIF wie der Browser (image-orientation)
    const QImage image = reader.read();
    return image.isNull() ? image : image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

} // namespace

BackgroundRenderer::BackgroundRenderer(QObject *parent)
    : QObject(parent)
{
    m_frameTimer.setInterval(kTransitionFrameMs);
    connect(&m_frameTimer, &QTimer::timeout, this, &BackgroundRenderer::onFrame);
}

void BackgroundRenderer::setFiles(const QString &dir, const dss::BackgroundFilesInfo &info)
{
    bool changedAny = false;
    for (const dss::BackgroundFileKind kind : dss::kBackgroundFileKinds) {
        const int index = int(kind); // gleiche Reihenfolge wie ImageIndex
        const dss::BackgroundFileInfo &file = info.at(kind);
        const QString sha = file.valid() ? file.sha256 : QString();
        if (sha == m_loadedSha[index] && (sha.isEmpty() || !m_images[index].isNull()))
            continue;
        m_images[index] = sha.isEmpty()
                              ? QImage()
                              : loadImage(QDir(dir).filePath(dss::backgroundFileName(kind)));
        m_loadedSha[index] = sha;
        changedAny = true;
    }
    if (changedAny) {
        ++m_serial;
        emit changed();
    }
}

void BackgroundRenderer::setImages(const QImage &image, const QImage &waves, const QImage &glow)
{
    const QImage images[kImageCount] = {image, waves, glow};
    for (int i = 0; i < kImageCount; ++i) {
        m_images[i] = images[i].isNull()
                          ? QImage()
                          : images[i].convertToFormat(QImage::Format_ARGB32_Premultiplied);
        m_loadedSha[i].clear();
    }
    ++m_serial;
    emit changed();
}

bool BackgroundRenderer::hasImages() const
{
    return std::none_of(m_images.begin(), m_images.end(),
                        [](const QImage &image) { return image.isNull(); });
}

void BackgroundRenderer::setRegler(dss::ReglerState *regler)
{
    m_regler = regler ? regler : &m_ownRegler;
    updateTimer();
    emit changed();
}

void BackgroundRenderer::setVote(std::optional<double> hue, double fromHue, qint64 elapsedMs)
{
    m_regler->setVote(hue, fromHue, elapsedMs);
    updateTimer();
    emit changed();
}

void BackgroundRenderer::updateTimer()
{
    if (transitionRunning())
        m_frameTimer.start();
    else
        m_frameTimer.stop();
}

void BackgroundRenderer::followCore(const dss::CoreClient *client, const QString &dir)
{
    const auto files = [this, client, dir] {
        if (const std::optional<dss::BackgroundFilesInfo> info = client->backgroundFiles())
            setFiles(dir, *info);
    };
    // elapsed_ms und anchor_elapsed_ms gelten beim Senden; die Zeit bis hier (Socket im selben
    // Rechner) zählt nicht. P17 B3: der ganze Stand mit Modus und Anker (Schnittstelle 24)
    const auto vote = [this, client] {
        if (const std::optional<dss::ColorVoteInfo> info = client->colorVote()) {
            m_regler->setFromCore(*info);
            updateTimer();
            emit changed();
        }
    };
    connect(client, &dss::CoreClient::backgroundFilesChanged, this, files);
    connect(client, &dss::CoreClient::colorVoteChanged, this, vote);
    files();
    vote();
}

double BackgroundRenderer::currentHue(const dss::BackgroundProperties &background) const
{
    if (background.hueMode != dss::HueMode::Vote)
        return background.hue;
    return m_regler->hue(m_regler->now()).value_or(background.hue);
}

double BackgroundRenderer::layerHue(const dss::BackgroundProperties &background) const
{
    if (background.hueMode != dss::HueMode::Vote)
        return background.hue;
    return m_regler->stepHue(m_regler->now()).value_or(background.hue);
}

bool BackgroundRenderer::transitionRunning() const
{
    return m_regler->running(m_regler->now());
}

void BackgroundRenderer::setClock(Clock clock)
{
    m_regler->setClock(std::move(clock));
}

void BackgroundRenderer::onFrame()
{
    // Das letzte Bild nach dem Ende des Übergangs zeigt den Zielfarbton genau. Im Durchlauf läuft
    // der Takt, bis der Modus wechselt; die Schichten zeichnet paint dabei nur bei neuer Stufe neu.
    if (!transitionRunning())
        m_frameTimer.stop();
    emit changed();
}

BackgroundRenderer::Entry &BackgroundRenderer::entry(const dss::Source &source) const
{
    // Bilder gelöschter Quellen nicht ewig halten: nur wenige Quellen gleichzeitig
    constexpr int kMaxEntries = 4;
    if (!m_entries.contains(source.id) && m_entries.size() >= kMaxEntries)
        m_entries.clear();
    return m_entries[source.id];
}

const BackgroundRenderer::Prepared &BackgroundRenderer::prepared(const dss::Source &source,
                                                                 const QSize &size) const
{
    Prepared &p = entry(source).prepared;
    if (p.size == size && p.serial == m_serial)
        return p;
    p.size = size;
    p.serial = m_serial;
    const QColor base(dss::kBackgroundBaseColor.r, dss::kBackgroundBaseColor.g,
                      dss::kBackgroundBaseColor.b);
    if (hasImages()) {
        p.ground = coverImage(m_images[kImage], size, base);
        p.waves = coverImage(m_images[kWaves], size, Qt::transparent);
        p.glow = coverImage(m_images[kGlow], size, Qt::transparent);
    } else {
        p.ground = coverImage(QImage(), size, base);
        p.waves = QImage();
        p.glow = QImage();
    }
    return p;
}

// Ebenen 1 und 2: Grundfarbe, bild.jpg und die drei Farbschichten beim Farbton hue, in Grösse size
// (Kasten oder verkleinert, P17 N2)
QImage BackgroundRenderer::renderLayers(const dss::Source &source, double hue, const QSize &size) const
{
    const Prepared &p = prepared(source, size);
    const dss::BackgroundProperties &bg = source.background;
    QImage image = p.ground.copy();
    drawLayer(&image, p.waves, dss::BackgroundLayer::Base, hue, bg, QPainter::CompositionMode_Overlay);
    drawLayer(&image, p.waves, dss::BackgroundLayer::Strong, hue, bg,
              QPainter::CompositionMode_HardLight);
    drawLayer(&image, p.glow, dss::BackgroundLayer::Glow, hue, bg, QPainter::CompositionMode_Screen);
    ++m_layerRenders;
    return image;
}

// Schatten des Reglers: schwarzer Kreis mit Mitte center im Quadrat side, weichgezeichnet. Je
// Leistenhöhe und Lage auf 1/kShadowSubpixel px nur einmal gerechnet; im Durchlauf wandert der
// Regler stufenlos, die Unschärfe je Bild wäre bei hoher Leiste teuer.
const QImage &BackgroundRenderer::knobShadow(int barHeight, int side, double radius, double sigma,
                                             const QPointF &center) const
{
    const quint64 key = (quint64(quint32(barHeight)) << 32)
                        | (quint64(quint16(std::lround(center.x() * kShadowSubpixel))) << 16)
                        | quint64(quint16(std::lround(center.y() * kShadowSubpixel)));
    const auto found = m_shadows.constFind(key);
    if (found != m_shadows.constEnd())
        return *found;
    constexpr int kMaxShadows = 4 * kShadowSubpixel; // Lagen von wenigen Leistenhöhen
    if (m_shadows.size() >= kMaxShadows)
        m_shadows.clear();
    QImage shadow(side, side, QImage::Format_ARGB32_Premultiplied);
    shadow.fill(Qt::transparent);
    {
        QPainter s(&shadow);
        s.setRenderHint(QPainter::Antialiasing);
        s.setPen(Qt::NoPen);
        s.setBrush(Qt::black);
        s.drawEllipse(center, radius, radius);
    }
    blurAlpha(&shadow, sigma);
    return *m_shadows.insert(key, shadow);
}

// Farbleiste und Regler (Plan 5.2, Punkt 5; Entscheid Lotse 12, P16 N1). Der Kreis liegt immer
// ganz im Bild: 1 px über dem unteren Rand (kKnobBottomGap), seine Mitte auf der Bahn knobTrack
// (Farbton 0 → 360). Der Verlauf der Leiste liegt auf derselben Bahn und geht davor und danach mit
// der Farbe des Endes weiter (0 und 360 sind dieselbe Farbe); die Leiste bleibt so über die ganze
// Breite, und unter dem Kreis steht seine Farbe. Über 0/360 springt der Kreis von einem Ende der
// Bahn zum anderen (gleiche Farbe). P17 B3: direkt auf den Maler, in jedem Bild über den Schichten.
void BackgroundRenderer::paintBar(QPainter *painter, const QSize &box, int barHeight, double hue) const
{
    const int w = box.width();
    const int h = box.height();
    const double bh = barHeight;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);

    const double radius = dss::kKnobRadiusFactor * bh; // Durchmesser 2,5 × Leistenhöhe
    const dss::KnobTrack track = dss::knobTrack(w, bh);
    QLinearGradient bar(track.start, 0, track.end, 0); // PadSpread: Enden gehen weiter
    for (const dss::ColorStop &stop : dss::barStops())
        bar.setColorAt(stop.position, toQColor(stop.color));
    painter->fillRect(QRectF(0, h - bh, w, bh), bar);

    const double ring = 0.25 * bh;     // weisser Ring innerhalb des Durchmessers
    const double sigma = 0.5 * bh / 2; // Unschärfe 0,5 × Leistenhöhe, Gauss mit halber Unschärfe
    const int margin = int(std::ceil(3 * sigma)) + 1;
    const int side = int(std::ceil(2 * radius)) + 2 * margin + 1;
    const double cy = h - radius - dss::kKnobBottomGap;
    const double cx = track.x(hue);
    // Schatten auf ganzen Pixeln ablegen, den Kreis darin um den Rest verschieben: drawImage an
    // einer gebrochenen Lage würde gerundet, der Schatten sässe bis 0,5 px neben dem Kreis
    const double sx = std::round(cx * kShadowSubpixel) / kShadowSubpixel;
    const QPoint origin(int(std::floor(sx - side / 2.0)), int(std::floor(cy - side / 2.0)));
    const QImage &shadow = knobShadow(barHeight, side, radius, sigma,
                                      QPointF(sx - origin.x(), cy - origin.y()));

    painter->setOpacity(painter->opacity() * 0.4); // Schatten Schwarz 40 %
    painter->drawImage(origin, shadow);
    painter->restore();
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(Qt::white);
    painter->drawEllipse(QPointF(cx, cy), radius, radius);
    painter->setBrush(toQColor(dss::barColor(hue)));
    painter->drawEllipse(QPointF(cx, cy), radius - ring, radius - ring);
    painter->restore();
}

QImage BackgroundRenderer::render(const dss::Source &source, double hue) const
{
    return render(source, hue, hue);
}

QImage BackgroundRenderer::render(const dss::Source &source, double layerHue, double knobHue) const
{
    QImage image = renderLayers(source, layerHue, boxSize(source));
    if (source.background.bar) {
        QPainter p(&image);
        paintBar(&p, image.size(), source.background.barHeight, knobHue);
    }
    return image;
}

void BackgroundRenderer::paint(QPainter *painter, const dss::Source &source) const
{
    const double hue = layerHue(source.background);
    const QSize size = boxSize(source);
    // P17 N2: Schichten höchstens in Gerätepixeln. Die Leinwand des Editors zeigt das Overlay
    // verkleinert (Lastprobe: 1920 x 1080 in 475 x 267); im Durchlauf mit Runde 1 min kommt alle
    // 83 ms eine neue Stufe, in voller Grösse kostete jede rund 30 ms. Massstab auf 1/kLayerScaleSteps
    // aufgerundet (beim Ziehen am Fenster nicht je Bild eine neue Grösse), nie über 1: bei Massstab 1
    // gleiches Bild wie vorher.
    const QTransform transform = painter->combinedTransform();
    const double deviceScale = std::sqrt(std::abs(transform.determinant()))
                               * (painter->device() ? painter->device()->devicePixelRatioF() : 1.0);
    const double scale = std::min(1.0, std::ceil(deviceScale * kLayerScaleSteps) / kLayerScaleSteps);
    const QSize pixels = scale >= 1 ? size
                                    : QSize(std::max(1, int(std::ceil(size.width() * scale))),
                                            std::max(1, int(std::ceil(size.height() * scale))));
    Drawn &d = entry(source).drawn;
    if (d.image.isNull() || d.size != pixels || d.serial != m_serial
        || d.background != source.background || d.hue != hue) {
        d.image = renderLayers(source, hue, pixels);
        d.size = pixels;
        d.serial = m_serial;
        d.background = source.background;
        d.hue = hue;
    }
    painter->drawImage(QRectF(0, 0, source.width, source.height), d.image);
    if (source.background.bar)
        paintBar(painter, size, source.background.barHeight, currentHue(source.background));
}
