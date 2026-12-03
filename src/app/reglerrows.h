#pragma once

#include "backgroundview.h"

#include <functional>

class QComboBox;
class QGridLayout;
class QLabel;
class QObject;
class QSlider;
class QSpinBox;
class QString;
class QWidget;

// P17 V1: Zeilen «Farbe» und «Runde» der Bereiche «Hintergrund» und «Farbfläche» (Checkliste
// docs/archiv/prompts/P17-quellen-checkliste.md, eine Hilfe statt zweier Kopien, Entscheid Lotse).
// Werte und Freigaben aus der Ansichtslogik (backgroundview.h, CLAUDE.md Regel 9).
struct ReglerRows
{
    QComboBox *choice = nullptr; // Daten: dss::ReglerChoice als int
    QSpinBox *cycle = nullptr;   // «Runde» in Minuten
};

// Hinweis der beiden Seiten (#hintLabel, gelb über state «warning»): drei Zeilen fest reserviert,
// schon beim Anlegen in der endgültigen Höhe (sonst springen die Zeilen darüber, Nacharbeit M1).
QLabel *hintRow(QWidget *page);
// Text, Tooltip (voller Text, falls die drei Zeilen nicht reichen) und state «warning» des Hinweises.
void showHint(QLabel *hint, const QString &text);

// Legt «Farbe» in Zeile row und «Runde» in Zeile row + 1 an: «Kanalpunkte», «Automatisch», «Fest»;
// withSourceFixed: vierter Eintrag «Fest (nur dieser Hintergrund)».
ReglerRows createReglerRows(QGridLayout *g, int row, bool withSourceFixed, QWidget *page);
// Wahl und Runde, ohne Änderungen auszulösen; keep: eine Änderung ist unterwegs, die Felder bleiben.
void showReglerRows(const ReglerRows &r, dss::ReglerChoice choice, int cycleMinutes, bool keep);
void enableReglerRows(const ReglerRows &r, bool edit, bool cycle);
// Eine Wahl ruft choose, eine neue Runde cycle.
void connectReglerRows(const ReglerRows &r, QObject *context,
                       const std::function<void(dss::ReglerChoice)> &choose,
                       const std::function<void(int)> &cycle);

// Reglerzeile wie «Lautstärke» auf der Seite «Video» (docks.cpp): Regler in Spalte 1, Wert rechts
// in Spalte 2 mit fester Breite für den längsten Text, damit der Wechsel des Wertes die Anordnung
// nicht ändert (Regel 9).
QSlider *sliderRow(QGridLayout *g, int row, const QString &label, int maximum,
                   const QString &longest, QLabel **value, QWidget *page);

// P17b-2: Zeile «Farbton» der Bereiche «Hintergrund» und «Farbfläche». Sie zeigt entweder den
// Farbton der Quelle (ganze Grad 0 bis kHueMax, meldet jeden Wert beim Ziehen) oder den festen
// Farbton des Kerns (halbe Grad 0 bis kReglerFixedHueMax, meldet erst beim Loslassen, damit nicht
// jeder Schritt kern.ini schreibt).
struct ReglerHueRow
{
    QSlider *slider = nullptr;
    QLabel *value = nullptr;
};
ReglerHueRow createReglerHueRow(QGridLayout *g, int row, QWidget *page);
// Stellt Bereich, Wert und Text ohne Änderungen auszulösen; keep: eine Änderung ist unterwegs oder
// der Regler wird gezogen, der Wert bleibt (der Bereich wechselt trotzdem mit fromCore).
void showReglerHue(const ReglerHueRow &r, bool fromCore, double hue, bool keep);
// Ein neuer Wert ruft sourceHue (ganze Grad) bzw. coreHue (halbe Grad), je nach letztem showReglerHue.
void connectReglerHue(const ReglerHueRow &r, QObject *context, const std::function<void(int)> &sourceHue,
                      const std::function<void(double)> &coreHue);
