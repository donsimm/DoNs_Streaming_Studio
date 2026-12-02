#pragma once

#include "colorareaview.h"
#include "overlay.h"

#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QObject;
class QSpinBox;
class QStackedWidget;
class QWidget;

// Seite «Farbfläche» im Dock «Eigenschaften» (P17, Checkliste
// docs/archiv/prompts/P17-quellen-checkliste.md). Gerüst aus G2, Felder seit F4 (Form, Randbreite,
// Eckenrundung, Glow, Jetzt); die Zeilen «Regler» baut V1, ohne docks.cpp zu ändern (Plan P17,
// Abschnitt 8.2). Texte und Freigaben aus der Ansichtslogik (colorareaview.h, CLAUDE.md Regel 9).
struct ColorAreaPropertiesPage
{
    QWidget *page = nullptr;
    QComboBox *shape = nullptr; // Daten: dss::ColorAreaShape als int
    QSpinBox *border = nullptr;
    QSpinBox *radius = nullptr;
    QCheckBox *glow = nullptr;
    QLabel *now = nullptr; // «Jetzt»
};

// Hängt die Seite an pages an.
ColorAreaPropertiesPage createColorAreaPage(QStackedWidget *pages);

// Felder aus der Quelle, ohne Änderungen auszulösen. Ein Feld, für das pending(Schlüssel) true
// ist, bleibt, wie der Nutzer es eingestellt hat (Änderung unterwegs).
void showColorAreaSource(const ColorAreaPropertiesPage &p, const dss::ColorAreaProperties &a,
                         const std::function<bool(const QString &)> &pending);
// Zeile «Jetzt».
void showColorAreaView(const ColorAreaPropertiesPage &p, const dss::ColorAreaPageView &view);
// Freigaben: alles mit edit, «Randbreite» nur zusätzlich beim Rahmen.
void enableColorAreaPage(const ColorAreaPropertiesPage &p, bool edit, bool border);
// Jede Eingabe ruft update mit der Änderung und ihrem Schlüssel (höchstens eine je Feld
// unterwegs, CoreClient::sendChange).
void connectColorAreaPage(const ColorAreaPropertiesPage &p, QObject *context,
                          const std::function<void(const dss::SourceChanges &, const QString &)> &update);
