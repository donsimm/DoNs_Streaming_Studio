#pragma once

class QStackedWidget;
class QWidget;

// Seite «Chat» im Dock «Eigenschaften» (P16, Checkliste docs/archiv/prompts/P16-quellen-checkliste.md).
// Gerüst aus G2: der leere Bereich «Chat» als Seite PropertiesDock::kChatPage; die Felder baut
// Spur A (A8) hier, ohne docks.cpp zu ändern (Plan P16, Abschnitt 8.2).
struct ChatPropertiesPage
{
    QWidget *page = nullptr;
};

// Hängt die Seite an pages an.
ChatPropertiesPage createChatPage(QStackedWidget *pages);
