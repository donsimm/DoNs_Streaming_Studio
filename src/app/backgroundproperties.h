#pragma once

#include "backgroundview.h"
#include "overlay.h"

#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QObject;
class QSlider;
class QSpinBox;
class QStackedWidget;
class QWidget;

// Seite «Hintergrund» im Dock «Eigenschaften» (P16, Checkliste
// docs/archiv/prompts/P16-quellen-checkliste.md). Gerüst aus G2, Felder seit B7; gebaut hier, ohne
// docks.cpp zu ändern (Plan P16, Abschnitt 8.2). Texte und Freigaben aus der Ansichtslogik
// (backgroundview.h, CLAUDE.md Regel 9).
struct BackgroundPropertiesPage
{
    QWidget *page = nullptr;
    QComboBox *hueMode = nullptr; // Daten: dss::HueMode als int
    QSlider *hue = nullptr;
    QLabel *hueValue = nullptr;
    QSlider *saturation = nullptr;
    QLabel *saturationValue = nullptr;
    QSlider *glow = nullptr;
    QLabel *glowValue = nullptr;
    QCheckBox *bar = nullptr;
    QSpinBox *barHeight = nullptr;
    QLabel *now = nullptr;  // «Jetzt»
    QLabel *hint = nullptr; // «Bilder fehlen: …», Höhe für zwei Zeilen immer da
};

// Hängt die Seite an pages an.
BackgroundPropertiesPage createBackgroundPage(QStackedWidget *pages);

// Felder aus der Quelle, ohne Änderungen auszulösen. Ein Feld, für das pending(Schlüssel) true
// ist, bleibt, wie der Nutzer es eingestellt hat (Änderung unterwegs).
void showBackgroundSource(const BackgroundPropertiesPage &p, const dss::BackgroundProperties &b,
                          const std::function<bool(const QString &)> &pending);
// Zeile «Jetzt», Hinweis und Tooltip des Farbtons.
void showBackgroundView(const BackgroundPropertiesPage &p, const dss::BackgroundPageView &view);
// Freigaben: alles mit edit, «Höhe der Leiste» nur zusätzlich mit Leiste.
void enableBackgroundPage(const BackgroundPropertiesPage &p, bool edit, bool barHeight);
// Jede Eingabe ruft update mit der Änderung und ihrem Schlüssel (höchstens eine je Feld
// unterwegs, CoreClient::sendChange).
void connectBackgroundPage(const BackgroundPropertiesPage &p, QObject *context,
                           const std::function<void(const dss::SourceChanges &, const QString &)> &update);
