#pragma once

class QStackedWidget;
class QWidget;

// Seite «Hintergrund» im Dock «Eigenschaften» (P16, Checkliste
// docs/archiv/prompts/P16-quellen-checkliste.md). Gerüst aus G2: der leere Bereich «Hintergrund»
// als Seite PropertiesDock::kBackgroundPage; die Felder baut Spur B (B7) hier, ohne docks.cpp zu
// ändern (Plan P16, Abschnitt 8.2).
struct BackgroundPropertiesPage
{
    QWidget *page = nullptr;
};

// Hängt die Seite an pages an.
BackgroundPropertiesPage createBackgroundPage(QStackedWidget *pages);
