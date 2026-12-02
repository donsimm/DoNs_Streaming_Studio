#include "backgroundfiles.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QTimeZone>
#include <QTimer>
#include <QtEndian>

#include <climits>

namespace dss {

namespace {

quint32 bigEndian32(const QByteArray &data, qsizetype at)
{
    return qFromBigEndian<quint32>(data.constData() + at);
}

quint16 bigEndian16(const QByteArray &data, qsizetype at)
{
    return qFromBigEndian<quint16>(data.constData() + at);
}

// PNG: Signatur, IHDR als erster Chunk; Alpha aus dem Farbtyp (4 Grau mit Alpha, 6 RGBA) oder
// einem Chunk tRNS vor IDAT (PNG 3, 11.2.1 und 11.3.1.1).
QString readPng(const QByteArray &data, int *width, int *height, bool *alpha)
{
    static const QByteArray signature("\x89PNG\r\n\x1a\n", 8);
    if (!data.startsWith(signature))
        return QStringLiteral("ist kein PNG");
    if (data.size() < 8 + 8 + 13 || data.mid(12, 4) != "IHDR" || bigEndian32(data, 8) != 13)
        return QStringLiteral("PNG ohne gültigen Kopf (IHDR)");
    const quint32 w = bigEndian32(data, 16);
    const quint32 h = bigEndian32(data, 20);
    const int colorType = quint8(data.at(25));
    *alpha = colorType == 4 || colorType == 6;
    // Chunks nach IHDR bis IDAT: tRNS?
    qsizetype at = 8 + 8 + 13 + 4;
    while (!*alpha && at + 8 <= data.size()) {
        const quint32 length = bigEndian32(data, at);
        const QByteArray type = data.mid(at + 4, 4);
        if (type == "IDAT" || type == "IEND")
            break;
        if (type == "tRNS")
            *alpha = true;
        at += 12 + qsizetype(length);
    }
    *width = int(qMin<quint32>(w, quint32(INT_MAX)));
    *height = int(qMin<quint32>(h, quint32(INT_MAX)));
    return QString();
}

// JPEG: SOI, danach Segmente bis zum ersten SOFn (Masse); SOS oder EOI davor: ungültig
// (ITU-T T.81, B.1.1.3 und B.2.2).
QString readJpeg(const QByteArray &data, int *width, int *height)
{
    if (data.size() < 4 || quint8(data.at(0)) != 0xFF || quint8(data.at(1)) != 0xD8
        || quint8(data.at(2)) != 0xFF)
        return QStringLiteral("ist kein JPEG");
    qsizetype at = 2;
    while (at + 4 <= data.size()) {
        if (quint8(data.at(at)) != 0xFF)
            return QStringLiteral("JPEG mit ungültigem Aufbau");
        while (at < data.size() && quint8(data.at(at)) == 0xFF)
            ++at; // Füllbytes
        if (at >= data.size())
            break;
        const int marker = quint8(data.at(at++));
        if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7))
            continue; // ohne Länge
        if (marker == 0xD9 || marker == 0xDA)
            break;
        if (at + 2 > data.size())
            break;
        const int length = bigEndian16(data, at);
        if (length < 2)
            return QStringLiteral("JPEG mit ungültigem Aufbau");
        const bool sof = marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8
                         && marker != 0xCC;
        if (sof) {
            if (length < 7 || at + 7 > data.size())
                break;
            *height = bigEndian16(data, at + 3);
            *width = bigEndian16(data, at + 5);
            return QString();
        }
        at += length;
    }
    return QStringLiteral("JPEG ohne Bildmasse (SOF)");
}

} // namespace

QString backgroundFileKey(BackgroundFileKind kind)
{
    switch (kind) {
    case BackgroundFileKind::Image:
        return QStringLiteral("image");
    case BackgroundFileKind::Waves:
        return QStringLiteral("waves");
    case BackgroundFileKind::Glow:
        return QStringLiteral("glow");
    }
    return {};
}

QString backgroundFileName(BackgroundFileKind kind)
{
    switch (kind) {
    case BackgroundFileKind::Image:
        return QStringLiteral("bild.jpg");
    case BackgroundFileKind::Waves:
        return QStringLiteral("maske-wellen.png");
    case BackgroundFileKind::Glow:
        return QStringLiteral("maske-glow.png");
    }
    return {};
}

QString backgroundFileSuffix(BackgroundFileKind kind)
{
    return kind == BackgroundFileKind::Image ? QStringLiteral("jpg") : QStringLiteral("png");
}

BackgroundFileInfo checkBackgroundFile(BackgroundFileKind kind, const QString &path)
{
    BackgroundFileInfo info;
    const QFileInfo fi(path);
    if (!fi.exists())
        return info;
    info.present = true;
    const QString name = backgroundFileName(kind);
    if (!fi.isFile()) {
        info.error = QStringLiteral("%1 ist keine Datei").arg(name);
        return info;
    }
    if (fi.size() > kBackgroundFileMaxBytes) {
        info.error = QStringLiteral("%1 ist grösser als 20 MiB").arg(name);
        return info;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        info.error = QStringLiteral("%1 lässt sich nicht lesen: %2").arg(name, file.errorString());
        return info;
    }
    const QByteArray data = file.read(kBackgroundFileMaxBytes + 1);
    if (data.size() > kBackgroundFileMaxBytes) {
        info.error = QStringLiteral("%1 ist grösser als 20 MiB").arg(name);
        return info;
    }
    int width = 0;
    int height = 0;
    QString error;
    if (kind == BackgroundFileKind::Image) {
        error = readJpeg(data, &width, &height);
    } else {
        bool alpha = false;
        error = readPng(data, &width, &height, &alpha);
        if (error.isEmpty() && !alpha)
            error = QStringLiteral("PNG ohne Alpha (Maske braucht Durchsichtigkeit)");
    }
    if (error.isEmpty() && (width < 1 || height < 1 || width > kBackgroundFileMaxSide
                            || height > kBackgroundFileMaxSide))
        error = QStringLiteral("Masse %1 × %2 ausserhalb von 1 bis %3 Pixeln")
                    .arg(width).arg(height).arg(kBackgroundFileMaxSide);
    if (!error.isEmpty()) {
        info.error = name + QStringLiteral(": ") + error;
        return info;
    }
    info.sha256 = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
    info.width = width;
    info.height = height;
    return info;
}

QString backgroundFileReference(BackgroundFileKind kind, const BackgroundFileInfo &info)
{
    if (!info.valid())
        return {};
    return QStringLiteral("hintergrund/") + info.sha256 + QLatin1Char('.') + backgroundFileSuffix(kind);
}

BackgroundFileWatcher::BackgroundFileWatcher(const QString &dir, int intervalMs, QObject *parent)
    : QObject(parent), m_dir(dir), m_timer(new QTimer(this))
{
    check();
    m_timer->setInterval(intervalMs);
    connect(m_timer, &QTimer::timeout, this, &BackgroundFileWatcher::check);
    m_timer->start();
}

QString BackgroundFileWatcher::pathOf(BackgroundFileKind kind) const
{
    return m_dir + QLatin1Char('/') + backgroundFileName(kind);
}

BackgroundFileWatcher::Seen BackgroundFileWatcher::seen(BackgroundFileKind kind) const
{
    const QFileInfo fi(pathOf(kind));
    if (!fi.exists())
        return {};
    return {true, fi.size(), fi.lastModified(QTimeZone::UTC)};
}

bool BackgroundFileWatcher::check()
{
    BackgroundFilesInfo next = m_info;
    for (BackgroundFileKind kind : kBackgroundFileKinds) {
        const Seen now = seen(kind);
        if (m_checked && now == m_seen[size_t(kind)])
            continue;
        m_seen[size_t(kind)] = now;
        next.at(kind) = checkBackgroundFile(kind, pathOf(kind));
    }
    m_checked = true;
    if (next == m_info)
        return false;
    for (BackgroundFileKind kind : kBackgroundFileKinds) {
        const BackgroundFileInfo &i = next.at(kind);
        if (i == m_info.at(kind))
            continue;
        if (!i.present)
            qInfo("Hintergrund: %s fehlt", qPrintable(backgroundFileName(kind)));
        else if (!i.valid())
            qWarning("Hintergrund: %s", qPrintable(i.error));
        else
            qInfo("Hintergrund: %s %d × %d, SHA-256 %s", qPrintable(backgroundFileName(kind)), i.width,
                  i.height, qPrintable(i.sha256));
    }
    m_info = next;
    emit changed();
    return true;
}

QString BackgroundFileWatcher::pathFor(const QString &reference)
{
    for (BackgroundFileKind kind : kBackgroundFileKinds) {
        if (backgroundFileReference(kind, m_info.at(kind)) != reference || reference.isEmpty())
            continue;
        // Geändert seit der letzten Prüfung: neu prüfen; geliefert wird nur, wenn der Inhalt
        // noch zum Namen passt.
        if (seen(kind) != m_seen[size_t(kind)]) {
            check();
            if (backgroundFileReference(kind, m_info.at(kind)) != reference)
                return {};
        }
        return pathOf(kind);
    }
    return {};
}

} // namespace dss
