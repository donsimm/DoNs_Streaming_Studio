#pragma once

#include <QString>

#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QSpinBox;
class QStackedWidget;
class QToolButton;
class QWidget;

namespace dss {
struct ChatProperties;
}

// Seite «Chat» im Dock «Eigenschaften» (P16 A8, Checkliste docs/archiv/prompts/P16-quellen-checkliste.md),
// Seite PropertiesDock::kChatPage. In eigener Datei, damit docks.cpp unverändert bleibt (Plan P16,
// Abschnitt 8.2). Hier wird nur aufgebaut und gefüllt; was die Felder tun, verbindet MainWindow
// (mainwindowedit.cpp).
struct ChatPropertiesPage
{
    QWidget *page = nullptr;
    QComboBox *platforms = nullptr;  // Daten: dss::ChatPlatforms als int
    QLabel *font = nullptr;          // nur Anzeige «Be Vietnam Pro» (Entscheid Lotse 3)
    QSpinBox *fontSize = nullptr;
    QSpinBox *maxMessages = nullptr; // 0 = «so viele wie passen»
    QComboBox *newestAt = nullptr;   // P17 C1, Daten: dss::ChatNewestAt als int
    QSpinBox *fadeAfter = nullptr;   // 0 = «nie»
    QToolButton *textColor = nullptr;
    QCheckBox *shadow = nullptr;
    QCheckBox *platformIcon = nullptr;
    QLabel *now = nullptr;           // «Jetzt»: Text aus dss::chatSourceNowText
};

// Hängt die Seite an pages an.
ChatPropertiesPage createChatPage(QStackedWidget *pages);

// Zeigt die Werte der Quelle ohne Änderungen auszulösen. pending(feld): Änderung des Feldes ist
// noch unterwegs, das Feld bleibt, wie der Nutzer es eingestellt hat (wie refreshProperties).
void showChatProperties(const ChatPropertiesPage &page, const dss::ChatProperties &chat,
                        const std::function<bool(const QString &)> &pending);
void setChatPageEnabled(const ChatPropertiesPage &page, bool enabled);
