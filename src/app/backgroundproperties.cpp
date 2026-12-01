#include "backgroundproperties.h"

#include "panels.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>

namespace {

// Pixelfeld wie pixelBox in docks.cpp (Suffix « px», keepValueVisible, ohne keyboardTracking),
// hier mit den Grenzen der Leiste. Eigene Kopie, weil die Spuren docks.cpp nicht ändern (Plan P16,
// Abschnitt 8.2).
QSpinBox *barHeightBox(QWidget *parent)
{
    auto *spin = new QSpinBox(parent);
    keepValueVisible(spin);
    spin->setRange(dss::kBarHeightMin, dss::kBarHeightMax);
    spin->setValue(dss::BackgroundProperties().barHeight);
    spin->setSuffix(QStringLiteral(" px"));
    spin->setKeyboardTracking(false);
    return spin;
}

// Reglerzeile wie «Lautstärke» auf der Seite «Video» (docks.cpp): Regler in Spalte 1, Wert rechts
// in Spalte 2 mit fester Breite für den längsten Text, damit der Wechsel des Wertes die Anordnung
// nicht ändert (Regel 9).
QSlider *sliderRow(QGridLayout *g, int row, const QString &label, int maximum,
                   const QString &longest, QLabel **value, QWidget *page)
{
    auto *slider = new QSlider(Qt::Horizontal, page);
    slider->setRange(0, maximum);
    slider->setPageStep(10);
    slider->setAccessibleName(label);
    *value = new QLabel(page);
    (*value)->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    (*value)->setText(longest);
    (*value)->setMinimumWidth((*value)->sizeHint().width());
    g->addWidget(new QLabel(label, page), row, 0);
    g->addWidget(slider, row, 1);
    g->addWidget(*value, row, 2);
    return slider;
}

QString degreesText(int value)
{
    return QStringLiteral("%1 °").arg(value);
}

QString percentText(int value)
{
    return QStringLiteral("%1 %").arg(value);
}

} // namespace

BackgroundPropertiesPage createBackgroundPage(QStackedWidget *pages)
{
    BackgroundPropertiesPage r;
    QGridLayout *g = nullptr;
    r.page = section(QStringLiteral("Hintergrund"), pages, &g);
    QWidget *page = r.page;

    r.hueMode = new QComboBox(page);
    r.hueMode->setAccessibleName(QStringLiteral("Farbe"));
    r.hueMode->addItem(QStringLiteral("Kanalpunkte"), int(dss::HueMode::Vote));
    r.hueMode->addItem(QStringLiteral("Fest"), int(dss::HueMode::Fixed));
    g->addWidget(new QLabel(QStringLiteral("Farbe"), page), 0, 0);
    g->addWidget(r.hueMode, 0, 1);

    r.hue = sliderRow(g, 1, QStringLiteral("Farbton"), dss::kHueMax, degreesText(dss::kHueMax),
                      &r.hueValue, page);
    r.saturation = sliderRow(g, 2, QStringLiteral("Sättigung"), dss::kSaturationMax,
                             percentText(dss::kSaturationMax), &r.saturationValue, page);
    r.glow = sliderRow(g, 3, QStringLiteral("Glow"), dss::kGlowMax, percentText(dss::kGlowMax),
                       &r.glowValue, page);

    // Kästchen über alle Spalten: Seine Breite bestimmt nicht die Spalte der Beschriftungen.
    r.bar = new QCheckBox(QStringLiteral("Farbleiste zeigen"), page);
    g->addWidget(r.bar, 4, 0, 1, 3);
    r.barHeight = barHeightBox(page);
    r.barHeight->setAccessibleName(QStringLiteral("Höhe der Leiste"));
    g->addWidget(new QLabel(QStringLiteral("Höhe der Leiste"), page), 5, 0);
    g->addWidget(r.barHeight, 5, 1);

    // «Jetzt» wie im Bereich «Chat-Bot», letzte Zeile der Seite (unter dem Hinweis): nur Text, ein
    // neuer Stand ändert nur den Text.
    r.now = new QLabel(QStringLiteral("–"), page);
    r.now->setTextFormat(Qt::PlainText);
    g->addWidget(new QLabel(QStringLiteral("Jetzt"), page), 7, 0);
    g->addWidget(r.now, 7, 1, 1, 2);

    // Hinweis zu den Bildern (#hintLabel, gelb über state), drei Zeilen immer reserviert (wie «Zustand» bei Twitch).
    r.hint = new QLabel(page);
    r.hint->setObjectName(QStringLiteral("hintLabel"));
    r.hint->setTextFormat(Qt::PlainText);
    r.hint->setWordWrap(true);
    r.hint->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    r.hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    r.hint->setFixedHeight(r.hint->fontMetrics().lineSpacing() * 3);
    g->addWidget(r.hint, 6, 0, 1, 3);

    g->setColumnStretch(1, 1);
    g->setRowStretch(8, 1);
    pages->addWidget(page);

    // Feste Namen für den Test des Fensters (tst_fensterbearbeiten); hint behält «hintLabel».
    for (const auto &[w, name] : std::initializer_list<std::pair<QWidget *, const char *>>{
             {r.hueMode, "backgroundHueMode"}, {r.hue, "backgroundHue"},
             {r.hueValue, "backgroundHueValue"}, {r.saturation, "backgroundSaturation"},
             {r.saturationValue, "backgroundSaturationValue"}, {r.glow, "backgroundGlow"},
             {r.glowValue, "backgroundGlowValue"}, {r.bar, "backgroundBar"},
             {r.barHeight, "backgroundBarHeight"}, {r.now, "backgroundNow"}})
        w->setObjectName(QString::fromLatin1(name));
    enableBackgroundPage(r, false, false);
    return r;
}

void showBackgroundSource(const BackgroundPropertiesPage &p, const dss::BackgroundProperties &b,
                          const std::function<bool(const QString &)> &pending)
{
    if (!pending(QStringLiteral("hueMode"))) {
        const QSignalBlocker block(p.hueMode);
        p.hueMode->setCurrentIndex(p.hueMode->findData(int(b.hueMode)));
    }
    for (const auto &[slider, value, key, number, text] :
         {std::tuple{p.hue, p.hueValue, QStringLiteral("hue"), b.hue, &degreesText},
          std::tuple{p.saturation, p.saturationValue, QStringLiteral("saturation"), b.saturation,
                     &percentText},
          std::tuple{p.glow, p.glowValue, QStringLiteral("glow"), b.glow, &percentText}}) {
        if (pending(key))
            continue;
        const QSignalBlocker block(slider);
        slider->setValue(number);
        value->setText(text(number));
    }
    if (!pending(QStringLiteral("bar"))) {
        const QSignalBlocker block(p.bar);
        p.bar->setChecked(b.bar);
    }
    if (!pending(QStringLiteral("barHeight")) && p.barHeight->value() != b.barHeight) {
        const QSignalBlocker block(p.barHeight);
        p.barHeight->setValue(b.barHeight);
    }
}

void showBackgroundView(const BackgroundPropertiesPage &p, const dss::BackgroundPageView &view)
{
    p.now->setText(view.nowText);
    p.hint->setText(view.hint);
    setStyleState(p.hint, view.hint.isEmpty() ? QString() : QStringLiteral("warning"));
    p.hue->setToolTip(view.hueToolTip);
}

void enableBackgroundPage(const BackgroundPropertiesPage &p, bool edit, bool barHeight)
{
    for (QWidget *w : std::initializer_list<QWidget *>{p.hueMode, p.hue, p.hueValue, p.saturation,
                                                       p.saturationValue, p.glow, p.glowValue,
                                                       p.bar})
        w->setEnabled(edit);
    p.barHeight->setEnabled(edit && barHeight);
}

void connectBackgroundPage(const BackgroundPropertiesPage &p, QObject *context,
                           const std::function<void(const dss::SourceChanges &, const QString &)> &update)
{
    QObject::connect(p.hueMode, &QComboBox::activated, context, [p, update](int index) {
        dss::SourceChanges c;
        c.hueMode = dss::HueMode(p.hueMode->itemData(index).toInt());
        update(c, QStringLiteral("hueMode"));
    });
    // Der Regler meldet beim Ziehen jeden Wert; der Schlüssel hält höchstens eine Änderung
    // unterwegs, der letzte Wert kommt an (wie «Lautstärke»).
    QObject::connect(p.hue, &QSlider::valueChanged, context, [p, update](int value) {
        p.hueValue->setText(degreesText(value));
        dss::SourceChanges c;
        c.hue = value;
        update(c, QStringLiteral("hue"));
    });
    QObject::connect(p.saturation, &QSlider::valueChanged, context, [p, update](int value) {
        p.saturationValue->setText(percentText(value));
        dss::SourceChanges c;
        c.saturation = value;
        update(c, QStringLiteral("saturation"));
    });
    QObject::connect(p.glow, &QSlider::valueChanged, context, [p, update](int value) {
        p.glowValue->setText(percentText(value));
        dss::SourceChanges c;
        c.glow = value;
        update(c, QStringLiteral("glow"));
    });
    QObject::connect(p.bar, &QCheckBox::clicked, context, [update](bool checked) {
        dss::SourceChanges c;
        c.bar = checked;
        update(c, QStringLiteral("bar"));
    });
    QObject::connect(p.barHeight, &QSpinBox::valueChanged, context, [update](int value) {
        dss::SourceChanges c;
        c.barHeight = value;
        update(c, QStringLiteral("barHeight"));
    });
}
