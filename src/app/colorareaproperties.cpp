#include "colorareaproperties.h"

#include "panels.h"
#include "reglerrows.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>

ColorAreaPropertiesPage createColorAreaPage(QStackedWidget *pages)
{
    ColorAreaPropertiesPage r;
    QGridLayout *g = nullptr;
    r.page = section(QStringLiteral("Farbfläche"), pages, &g);
    QWidget *page = r.page;
    const dss::ColorAreaProperties defaults;

    // Rahmen zuerst: Standard beim Hinzufügen (Plan P17, Abschnitt 2)
    r.shape = new QComboBox(page);
    r.shape->setAccessibleName(QStringLiteral("Form"));
    r.shape->addItem(QStringLiteral("Rahmen"), int(dss::ColorAreaShape::Frame));
    r.shape->addItem(QStringLiteral("Fläche"), int(dss::ColorAreaShape::Fill));
    g->addWidget(new QLabel(QStringLiteral("Form"), page), 0, 0);
    g->addWidget(r.shape, 0, 1);

    r.border = pixelBox(defaults.border, dss::kColorAreaBorderMin, page, dss::kColorAreaBorderMax);
    r.border->setAccessibleName(QStringLiteral("Randbreite"));
    g->addWidget(new QLabel(QStringLiteral("Randbreite"), page), 1, 0);
    g->addWidget(r.border, 1, 1);

    r.radius = pixelBox(defaults.radius, 0, page, dss::kColorAreaRadiusMax);
    r.radius->setAccessibleName(QStringLiteral("Eckenrundung"));
    g->addWidget(new QLabel(QStringLiteral("Eckenrundung"), page), 2, 0);
    g->addWidget(r.radius, 2, 1);

    // Kästchen über alle Spalten: Seine Breite bestimmt nicht die Spalte der Beschriftungen.
    r.glow = new QCheckBox(QStringLiteral("Glow (läuft um den Rahmen)"), page);
    g->addWidget(r.glow, 3, 0, 1, 3);

    // V1: «Farbe» mit «Kanalpunkte», «Automatisch», seit P17b-2 «Fest» für alle Quellen (ohne «Fest
    // (nur dieser Hintergrund)», die Farbe kommt immer vom Regler) und «Runde», gleicher Regler wie
    // im Bereich «Hintergrund» (reglerrows.h)
    r.regler = createReglerRows(g, 4, false, page);

    // P17b-2: «Farbton» wie im Bereich «Hintergrund», immer da und nur bei «Fest» frei (keine
    // Änderung der Anordnung beim Wechsel, Regel 9)
    r.hue = createReglerHueRow(g, 6, page);

    // Hinweis zu fremden Belohnungen wie im Bereich «Hintergrund» über «Jetzt»
    r.hint = hintRow(page);
    g->addWidget(r.hint, 7, 0, 1, 3);

    // «Jetzt» wie im Bereich «Hintergrund», letzte Zeile der Seite: nur Text, ein neuer Stand
    // ändert nur den Text.
    r.now = new QLabel(QStringLiteral("–"), page);
    r.now->setTextFormat(Qt::PlainText);
    g->addWidget(new QLabel(QStringLiteral("Jetzt"), page), 8, 0);
    g->addWidget(r.now, 8, 1, 1, 2);

    g->setColumnStretch(1, 1);
    g->setRowStretch(9, 1);
    pages->addWidget(page);

    // Feste Namen für den Test des Fensters (tst_fensterbearbeiten); hint behält «hintLabel».
    for (const auto &[w, name] : std::initializer_list<std::pair<QWidget *, const char *>>{
             {r.shape, "colorAreaShape"}, {r.border, "colorAreaBorder"},
             {r.radius, "colorAreaRadius"}, {r.glow, "colorAreaGlow"},
             {r.regler.choice, "colorAreaColor"}, {r.regler.cycle, "colorAreaCycle"},
             {r.hue.slider, "colorAreaHue"}, {r.hue.value, "colorAreaHueValue"},
             {r.now, "colorAreaNow"}})
        w->setObjectName(QString::fromLatin1(name));
    enableColorAreaPage(r, false, {});
    return r;
}

void showColorAreaSource(const ColorAreaPropertiesPage &p, const dss::ColorAreaProperties &a,
                         const std::function<bool(const QString &)> &pending)
{
    if (!pending(QStringLiteral("colorAreaShape"))) {
        const QSignalBlocker block(p.shape);
        p.shape->setCurrentIndex(p.shape->findData(int(a.shape)));
    }
    setSpin(p.border, a.border, pending(QStringLiteral("colorAreaBorder")));
    setSpin(p.radius, a.radius, pending(QStringLiteral("colorAreaRadius")));
    if (!pending(QStringLiteral("colorAreaGlow"))) {
        const QSignalBlocker block(p.glow);
        p.glow->setChecked(a.glow);
    }
}

void showColorAreaView(const ColorAreaPropertiesPage &p, const dss::ColorAreaPageView &view,
                       bool keepRegler)
{
    showReglerRows(p.regler, view.choice, view.cycleMinutes, keepRegler);
    showReglerHue(p.hue, true, view.hue, keepRegler);
    p.hue.slider->setToolTip(view.hueToolTip);
    p.now->setText(view.nowText);
    showHint(p.hint, view.hint);
}

void enableColorAreaPage(const ColorAreaPropertiesPage &p, bool edit, const dss::ColorAreaPageView &view)
{
    for (QWidget *w : std::initializer_list<QWidget *>{p.shape, p.radius, p.glow})
        w->setEnabled(edit);
    p.border->setEnabled(edit && view.borderEnabled);
    enableReglerRows(p.regler, edit, view.cycleEnabled);
    p.hue.slider->setEnabled(edit && view.hueEnabled);
    p.hue.value->setEnabled(edit && view.hueEnabled);
}

void connectColorAreaPage(const ColorAreaPropertiesPage &p, QObject *context,
                          const std::function<void(const dss::SourceChanges &, const QString &)> &update,
                          const std::function<void(dss::ReglerChoice)> &choose,
                          const std::function<void(int)> &cycle,
                          const std::function<void(double)> &fixedHue)
{
    connectReglerRows(p.regler, context, choose, cycle);
    // Die Farbfläche hat keinen eigenen Farbton: der Regler zeigt nur den des Kerns.
    connectReglerHue(p.hue, context, [](int) {}, fixedHue);
    QObject::connect(p.shape, &QComboBox::activated, context, [p, update](int index) {
        dss::SourceChanges c;
        c.colorAreaShape = dss::ColorAreaShape(p.shape->itemData(index).toInt());
        update(c, QStringLiteral("colorAreaShape"));
    });
    QObject::connect(p.border, &QSpinBox::valueChanged, context, [update](int value) {
        dss::SourceChanges c;
        c.colorAreaBorder = value;
        update(c, QStringLiteral("colorAreaBorder"));
    });
    QObject::connect(p.radius, &QSpinBox::valueChanged, context, [update](int value) {
        dss::SourceChanges c;
        c.colorAreaRadius = value;
        update(c, QStringLiteral("colorAreaRadius"));
    });
    QObject::connect(p.glow, &QCheckBox::clicked, context, [update](bool checked) {
        dss::SourceChanges c;
        c.colorAreaGlow = checked;
        update(c, QStringLiteral("colorAreaGlow"));
    });
}
