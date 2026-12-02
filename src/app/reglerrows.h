#pragma once

#include "backgroundview.h"

#include <functional>

class QComboBox;
class QGridLayout;
class QLabel;
class QObject;
class QSpinBox;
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

// Legt «Farbe» in Zeile row und «Runde» in Zeile row + 1 an; withFixed: dritter Eintrag «Fest».
ReglerRows createReglerRows(QGridLayout *g, int row, bool withFixed, QWidget *page);
// Wahl und Runde, ohne Änderungen auszulösen; keep: eine Änderung ist unterwegs, die Felder bleiben.
void showReglerRows(const ReglerRows &r, dss::ReglerChoice choice, int cycleMinutes, bool keep);
void enableReglerRows(const ReglerRows &r, bool edit, bool cycle);
// Eine Wahl ruft choose, eine neue Runde cycle.
void connectReglerRows(const ReglerRows &r, QObject *context,
                       const std::function<void(dss::ReglerChoice)> &choose,
                       const std::function<void(int)> &cycle);
