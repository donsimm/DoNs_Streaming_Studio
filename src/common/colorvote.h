#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>

#include <array>
#include <optional>

// Abstimmung über die Farbe des Hintergrunds mit Kanalpunkten (P16 B5, Plan Abschnitt 5.3) und die
// Datei <Datenordner>/farbwahl.json. Nur Qt Core (CLAUDE.md Regel 9).
//
// - Sechs Farben mit festem Farbton (OKLCH). Jede Einlösung legt ihre Kosten auf ihre Farbe; das
//   Gewicht verblasst mit 2^(−Alter / Halbwertszeit).
// - Ziel «Spitze mit Nachbarn» (Entscheid Lotse 9): gewichteter Mittelwert der Bögen von der Spitze
//   zu ihren zwei Nachbarn in der Liste (Violett und Rot sind Nachbarn).
// - Die Uhr ist ersetzbar: jede Abfrage bekommt den Zeitpunkt now. Den Takt (jede Minute) und das
//   verzögerte Speichern über SaveScheduler macht der Kern (B6); hier nur Modell und Format.

namespace dss {

inline constexpr int kColorVoteFormatVersion = 1;
inline constexpr char kColorVoteFileName[] = "farbwahl.json";
inline constexpr int kColorVoteCountedMax = 500;   // letzte redemption_id gegen doppeltes Zählen
inline constexpr int kColorVoteDefaultCost = 250;  // kern.ini [farbwahl] kosten (Entscheid Lotse 10)
inline constexpr int kColorVoteDefaultHalfLifeMinutes = 30;
inline constexpr int kColorVoteMinHalfLifeMinutes = 1;
inline constexpr int kColorVoteMaxHalfLifeMinutes = 1440;
inline constexpr double kColorVoteMinWeight = 1;     // darunter zählt die Farbe als ohne Gewicht
inline constexpr double kColorVoteMinHueChange = 2;  // Grad; kleinere Änderungen behalten das Ziel
inline constexpr qint64 kColorVoteRecalcMs = 60000;  // Neu rechnen fürs Verblassen (Takt im Kern)

// Reihenfolge der Liste = Reihenfolge auf dem Farbkreis
enum class VoteColor { Red, Orange, Green, Turquoise, Blue, Violet };
inline constexpr int kVoteColorCount = 6;
inline constexpr std::array<VoteColor, kVoteColorCount> kVoteColors{
    VoteColor::Red, VoteColor::Orange, VoteColor::Green, VoteColor::Turquoise, VoteColor::Blue, VoteColor::Violet};

QString voteColorKey(VoteColor color);  // "red", "orange", "green", "turquoise", "blue", "violet"
std::optional<VoteColor> voteColorFromKey(const QString &key);
QString voteColorName(VoteColor color); // "Rot", "Orange", "Grün", "Türkis", "Blau", "Violett"
double voteColorHue(VoteColor color);   // 25, 60, 145, 195, 255, 305

// P16 B9 (Plan 5.5): feste Kennung einer Farbe im Probelauf (dss-cli probelauf-farbe), «vorfuehrung-red»
// usw. Der Kern nimmt sie nur bei Ereignissen mit der Marke demo als diese Farbe an.
QString demoRewardId(VoteColor color);
std::optional<VoteColor> voteColorForDemoReward(const QString &rewardId);

// Herkunft einer Belohnung auf Twitch: vom Studio angelegt oder fremd (gleicher Titel schon da)
enum class RewardOrigin { Studio, Foreign };
QString rewardOriginKey(RewardOrigin origin); // "studio", "foreign"

struct ColorReward
{
    QString id; // Kennung der Belohnung auf Twitch
    RewardOrigin origin = RewardOrigin::Studio;
    bool operator==(const ColorReward &) const = default;
};

// Gewicht zum Zeitpunkt at (dem letzten Mal, als die Farbe Punkte bekam); ohne Punkte ist at
// ungültig und weight 0.
struct ColorWeight
{
    double weight = 0;
    QDateTime at; // UTC
    bool operator==(const ColorWeight &) const = default;
};

// Inhalt von farbwahl.json, ohne Zuschauernamen
struct ColorVoteData
{
    std::array<ColorWeight, kVoteColorCount> weights; // Index wie kVoteColors
    QMap<VoteColor, ColorReward> rewards;
    QStringList counted;          // älteste zuerst, höchstens kColorVoteCountedMax
    std::optional<double> hue;    // letztes Ziel, 0 bis unter 360

    bool operator==(const ColorVoteData &) const = default;
};

// Liest streng: format_version 1, alle sechs Farben mit weight (Zahl ab 0) und at (Zeitpunkt nach
// ISO 8601 oder null, null nur bei weight 0), reward_ids nur bekannte Farben mit nicht leerer id und
// origin studio oder foreign, keine Kennung doppelt, counted höchstens 500 nicht leere Texte ohne
// Doppelte, hue Zahl 0 bis unter 360 oder null. Unbekannte oder fehlende Felder machen die Datei
// ungültig (die Datei gehört nur dem Kern, wie liste.json).
QByteArray serializeColorVote(const ColorVoteData &data);
bool parseColorVote(const QByteArray &bytes, ColorVoteData *data, QString *error);

class ColorVote
{
public:
    enum class AddResult {
        Counted,   // gezählt
        Duplicate, // redemption_id schon gezählt
        Invalid,   // leere Kennung, Kosten unter 1 oder ungültiger Zeitpunkt
    };

    enum class LoadResult {
        Missing, // keine Datei: leerer Stand
        Loaded,
        Invalid, // Datei ungültig: leerer Stand, save() überschreibt sie nicht
    };

    // Halbwertszeit in Minuten, begrenzt auf 1 bis 1440
    void setHalfLifeMinutes(int minutes);
    int halfLifeMinutes() const { return m_halfLifeMinutes; }

    const ColorVoteData &data() const { return m_data; }
    // Ersetzt den Stand, ohne «geändert» zu setzen
    void setData(const ColorVoteData &data);

    // Einlösung zählen. at ist der Zeitpunkt der Einlösung; liegt er vor dem letzten Mal, als die
    // Farbe Punkte bekam (Nachholen beim Start), zählt die Einlösung entsprechend verblasst.
    AddResult addRedemption(const QString &redemptionId, VoteColor color, qint64 cost, const QDateTime &at);
    bool isCounted(const QString &redemptionId) const { return m_counted.contains(redemptionId); }
    // P16 B6, color_vote_reset: Gewichte und Ziel leeren. Belohnungen und counted bleiben (eine schon
    // gezählte Einlösung zählt auch nach dem Leeren nicht noch einmal).
    void reset();

    void setReward(VoteColor color, const ColorReward &reward);
    std::optional<VoteColor> colorForReward(const QString &rewardId) const;

    // Gewicht einer Farbe zum Zeitpunkt now (verblasst)
    double weight(VoteColor color, const QDateTime &now) const;
    // Zielfarbton ohne Schwelle; leer, wenn keine Farbe mindestens kColorVoteMinWeight hat
    std::optional<double> targetHue(const QDateTime &now) const;
    // Neu rechnen (bei jeder Einlösung und jede Minute): übernimmt das Ziel in data().hue, wenn noch
    // keins da war oder es sich um mindestens kColorVoteMinHueChange Grad ändert. true = neues Ziel
    // (der Übergang beginnt). Ohne Gewicht bleibt das letzte Ziel.
    bool update(const QDateTime &now);
    // P17 B1: Ziel ohne Schwelle setzen (Wechsel «Automatisch» → «Kanalpunkte», Plan P17 3.1)
    void setHue(double hue);

    bool changed() const { return m_changed; }
    void clearChanged() { m_changed = false; }

    // Datei lesen und atomar schreiben (QSaveFile). Ungültige Datei: *error mit der Meldung, leerer
    // Stand, und save() lehnt ab, bis load() die Datei wieder gültig liest.
    LoadResult load(const QString &path, QString *error);
    bool save(const QString &path, QString *error);
    bool fileInvalid() const { return m_fileInvalid; }

private:
    double decayed(const ColorWeight &weight, const QDateTime &now) const;

    ColorVoteData m_data;
    QSet<QString> m_counted;
    int m_halfLifeMinutes = kColorVoteDefaultHalfLifeMinutes;
    bool m_changed = false;
    bool m_fileInvalid = false;
};

} // namespace dss
