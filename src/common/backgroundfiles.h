#pragma once

#include <QDateTime>
#include <QObject>
#include <QString>

#include <array>

class QTimer;

// Bilder des Nutzers für die Hintergrund-Quelle (P16 B2, Plan Abschnitt 5.1). Sie liegen in
// userBackgroundDir() (configpaths.h) und nie im Repo; beide Versionen lesen sie nur.
// Geprüft wird nach den ersten Bytes, nicht nach der Endung, ohne Qt Gui (CLAUDE.md Regel 9):
// bild.jpg muss JPEG sein, die Masken PNG mit Alpha (Farbtyp 4 oder 6 oder Chunk tRNS).
// Quellen: PNG https://www.w3.org/TR/png-3/ (Signatur 5.2, IHDR 11.2.1, tRNS 11.3.1.1),
// JPEG ITU-T T.81 https://www.w3.org/Graphics/JPEG/itu-t81.pdf (Marker B.1.1.3, SOFn B.2.2).

namespace dss {

enum class BackgroundFileKind { Image, Waves, Glow };
inline constexpr int kBackgroundFileCount = 3;
inline constexpr qint64 kBackgroundFileMaxBytes = 20 * 1024 * 1024;
// Grösste Seite in Pixeln: schützt die Zeichner vor riesigen Bildern in kleinen Dateien.
inline constexpr int kBackgroundFileMaxSide = 8192;
inline constexpr int kBackgroundCheckIntervalMs = 10 * 1000;

inline constexpr std::array<BackgroundFileKind, kBackgroundFileCount> kBackgroundFileKinds = {
    BackgroundFileKind::Image, BackgroundFileKind::Waves, BackgroundFileKind::Glow};

// Schlüssel in background_files und in den Daten der Seite: "image", "waves", "glow".
QString backgroundFileKey(BackgroundFileKind kind);
// Name im Ordner: "bild.jpg", "maske-wellen.png", "maske-glow.png" (wie in der Vorlage).
QString backgroundFileName(BackgroundFileKind kind);
// Endung der gelieferten Datei: "jpg" bzw. "png".
QString backgroundFileSuffix(BackgroundFileKind kind);

// Stand einer Datei. present: Datei liegt im Ordner. Gültig ist sie, wenn present und error leer;
// nur dann sind sha256 (Kleinbuchstaben), width und height gesetzt.
struct BackgroundFileInfo
{
    bool present = false;
    QString sha256;
    int width = 0;
    int height = 0;
    QString error; // Meldung auf Deutsch bei ungültiger Datei

    bool valid() const { return present && error.isEmpty(); }
    bool operator==(const BackgroundFileInfo &) const = default;
};

struct BackgroundFilesInfo
{
    std::array<BackgroundFileInfo, kBackgroundFileCount> files;

    const BackgroundFileInfo &at(BackgroundFileKind kind) const { return files[size_t(kind)]; }
    BackgroundFileInfo &at(BackgroundFileKind kind) { return files[size_t(kind)]; }
    bool operator==(const BackgroundFilesInfo &) const = default;
};

// Prüft eine Datei vollständig (Art, Grösse, Masse, SHA-256).
BackgroundFileInfo checkBackgroundFile(BackgroundFileKind kind, const QString &path);

// Verweis für die Seite: "hintergrund/<sha256>.<jpg|png>", leer bei ungültiger Datei.
QString backgroundFileReference(BackgroundFileKind kind, const BackgroundFileInfo &info);

// Prüft den Ordner beim Start und danach alle kBackgroundCheckIntervalMs. Eine Datei wird nur neu
// gelesen, wenn sich Änderungszeit oder Grösse geändert haben. Nur Qt Core.
class BackgroundFileWatcher : public QObject
{
    Q_OBJECT

public:
    explicit BackgroundFileWatcher(const QString &dir, int intervalMs = kBackgroundCheckIntervalMs,
                                   QObject *parent = nullptr);

    QString dir() const { return m_dir; }
    const BackgroundFilesInfo &info() const { return m_info; }

    // Sofort prüfen; true und changed(), wenn sich der Stand geändert hat.
    bool check();

    // Pfad der Datei zu einem Verweis "hintergrund/<sha256>.<endung>", leer, wenn kein gültiger
    // Stand dazu passt oder die Datei seit der letzten Prüfung geändert wurde (Änderungszeit oder
    // Grösse; dann wird gleich neu geprüft). So liefert der Server unter einem Namen nie einen
    // anderen Inhalt.
    QString pathFor(const QString &reference);

signals:
    void changed();

private:
    struct Seen
    {
        bool exists = false;
        qint64 size = -1;
        QDateTime modified;
        bool operator==(const Seen &) const = default;
    };
    Seen seen(BackgroundFileKind kind) const;
    QString pathOf(BackgroundFileKind kind) const;

    QString m_dir;
    QTimer *m_timer = nullptr;
    BackgroundFilesInfo m_info;
    std::array<Seen, kBackgroundFileCount> m_seen;
    bool m_checked = false;
};

} // namespace dss
