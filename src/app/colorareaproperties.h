#pragma once

#include "colorareaview.h"
#include "overlay.h"
#include "reglerrows.h"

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
// Eckenrundung, Glow, Jetzt), seit V1 die Zeilen «Farbe», «Runde» und der Hinweis; gebaut hier,
// ohne docks.cpp zu ändern (Plan P17, Abschnitt 8.2). Texte und Freigaben aus der Ansichtslogik
// (colorareaview.h, CLAUDE.md Regel 9).
struct ColorAreaPropertiesPage
{
    QWidget *page = nullptr;
    QComboBox *shape = nullptr; // Daten: dss::ColorAreaShape als int
    QSpinBox *border = nullptr;
    QSpinBox *radius = nullptr;
    QCheckBox *glow = nullptr;
    ReglerRows regler;      // V1: «Farbe» (Kanalpunkte, Automatisch, seit P17b-2 Fest) und «Runde»
    ReglerHueRow hue;       // P17b-2: fester Farbton des Kerns, P17b-3: grau nur bei Automatisch
    QLabel *hint = nullptr; // V1: fremde Belohnungen im Durchlauf; Höhe für drei Zeilen immer da
    QLabel *now = nullptr;  // «Jetzt»
};

// Hängt die Seite an pages an.
ColorAreaPropertiesPage createColorAreaPage(QStackedWidget *pages);

// Felder aus der Quelle, ohne Änderungen auszulösen. Ein Feld, für das pending(Schlüssel) true
// ist, bleibt, wie der Nutzer es eingestellt hat (Änderung unterwegs).
void showColorAreaSource(const ColorAreaPropertiesPage &p, const dss::ColorAreaProperties &a,
                         const std::function<bool(const QString &)> &pending);
// «Farbe», «Runde», «Farbton» (nicht bei keepRegler: Änderung unterwegs), Hinweis und Zeile «Jetzt».
void showColorAreaView(const ColorAreaPropertiesPage &p, const dss::ColorAreaPageView &view,
                       bool keepRegler);
// Freigaben: alles mit edit, «Randbreite», «Runde» und «Farbton» nach view.
void enableColorAreaPage(const ColorAreaPropertiesPage &p, bool edit, const dss::ColorAreaPageView &view);
// Jede Eingabe ruft update mit der Änderung und ihrem Schlüssel (höchstens eine je Feld
// unterwegs, CoreClient::sendChange); «Farbe» ruft choose, «Runde» cycle, «Farbton» fixedHue.
void connectColorAreaPage(const ColorAreaPropertiesPage &p, QObject *context,
                          const std::function<void(const dss::SourceChanges &, const QString &)> &update,
                          const std::function<void(dss::ReglerChoice)> &choose,
                          const std::function<void(int)> &cycle,
                          const std::function<void(double)> &fixedHue);
