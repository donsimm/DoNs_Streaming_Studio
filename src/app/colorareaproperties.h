#pragma once

class QStackedWidget;
class QWidget;

// Seite «Farbfläche» im Dock «Eigenschaften» (P17, Checkliste
// docs/archiv/prompts/P17-quellen-checkliste.md). Gerüst aus G2: der leere Bereich «Farbfläche»
// als Seite PropertiesDock::kColorAreaPage; die Felder baut Spur A (F4) hier, die Zeilen
// «Regler» V1, ohne docks.cpp zu ändern (Plan P17, Abschnitt 8.2).
struct ColorAreaPropertiesPage
{
    QWidget *page = nullptr;
};

// Hängt die Seite an pages an.
ColorAreaPropertiesPage createColorAreaPage(QStackedWidget *pages);
