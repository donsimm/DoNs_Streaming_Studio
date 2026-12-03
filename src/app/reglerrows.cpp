#include "reglerrows.h"

#include "panels.h"

#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>

#include <cmath>

QLabel *hintRow(QWidget *page)
{
    auto *hint = new QLabel(page);
    hint->setObjectName(QStringLiteral("hintLabel"));
    hint->setTextFormat(Qt::PlainText);
    hint->setWordWrap(true);
    hint->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    hint->setFixedHeight(hint->fontMetrics().lineSpacing() * 3);
    return hint;
}

void showHint(QLabel *hint, const QString &text)
{
    hint->setText(text);
    // Voller Text auch dann, wenn mehr als drei Zeilen anfallen und die feste Höhe abschneidet
    hint->setToolTip(text);
    setStyleState(hint, text.isEmpty() ? QString() : QStringLiteral("warning"));
}

ReglerRows createReglerRows(QGridLayout *g, int row, bool withSourceFixed, QWidget *page)
{
    ReglerRows r;
    r.choice = new QComboBox(page);
    r.choice->setAccessibleName(QStringLiteral("Farbe"));
    r.choice->addItem(QStringLiteral("Kanalpunkte"), int(dss::ReglerChoice::Points));
    r.choice->addItem(QStringLiteral("Automatisch"), int(dss::ReglerChoice::Auto));
    r.choice->addItem(QStringLiteral("Fest"), int(dss::ReglerChoice::Fixed));
    if (withSourceFixed)
        r.choice->addItem(QStringLiteral("Fest (nur dieser Hintergrund)"), int(dss::ReglerChoice::SourceFixed));
    r.choice->setToolTip(dss::reglerChoiceToolTip(withSourceFixed));
    g->addWidget(new QLabel(QStringLiteral("Farbe"), page), row, 0);
    g->addWidget(r.choice, row, 1);

    // Zahlenfeld mit Einheit wie die Felder des Chats: meldet erst nach Enter, beim Verlassen oder
    // mit den Pfeilen (numberBox).
    r.cycle = numberBox(dss::kReglerCycleMinMinutes, dss::kReglerCycleMaxMinutes, QStringLiteral(" min"), page);
    r.cycle->setValue(dss::kReglerCycleDefaultMinutes);
    r.cycle->setAccessibleName(QStringLiteral("Runde"));
    r.cycle->setToolTip(dss::reglerCycleToolTip());
    g->addWidget(new QLabel(QStringLiteral("Runde"), page), row + 1, 0);
    g->addWidget(r.cycle, row + 1, 1);
    return r;
}

void showReglerRows(const ReglerRows &r, dss::ReglerChoice choice, int cycleMinutes, bool keep)
{
    if (keep)
        return;
    {
        const QSignalBlocker block(r.choice);
        r.choice->setCurrentIndex(r.choice->findData(int(choice)));
    }
    if (r.cycle->value() != cycleMinutes) {
        const QSignalBlocker block(r.cycle);
        r.cycle->setValue(cycleMinutes);
    }
}

void enableReglerRows(const ReglerRows &r, bool edit, bool cycle)
{
    r.choice->setEnabled(edit);
    r.cycle->setEnabled(edit && cycle);
}

void connectReglerRows(const ReglerRows &r, QObject *context,
                       const std::function<void(dss::ReglerChoice)> &choose,
                       const std::function<void(int)> &cycle)
{
    QObject::connect(r.choice, &QComboBox::activated, context, [r, choose](int index) {
        choose(dss::ReglerChoice(r.choice->itemData(index).toInt()));
    });
    QObject::connect(r.cycle, &QSpinBox::valueChanged, context, cycle);
}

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

namespace {

// Eigenschaft am Regler: true, solange er den festen Farbton des Kerns in halben Grad zeigt
constexpr char kFromCore[] = "reglerFromCore";
constexpr int kHalfSteps = int(1 / dss::kReglerStepDegrees);

QString hueText(const QSlider *slider, int value)
{
    if (!slider->property(kFromCore).toBool())
        return QStringLiteral("%1 °").arg(value);
    // Halbe Grad mit Komma (Schweizer Schreibweise der Oberfläche), ganze ohne
    return value % kHalfSteps ? QStringLiteral("%1,5 °").arg(value / kHalfSteps)
                              : QStringLiteral("%1 °").arg(value / kHalfSteps);
}

} // namespace

ReglerHueRow createReglerHueRow(QGridLayout *g, int row, QWidget *page)
{
    ReglerHueRow r;
    // Breite für den längsten Text beider Bereiche («359,5 °»)
    r.slider = sliderRow(g, row, QStringLiteral("Farbton"), dss::kHueMax,
                         QStringLiteral("%1,5 °").arg(int(dss::kReglerFixedHueMax)), &r.value, page);
    r.value->setText(hueText(r.slider, r.slider->value()));
    return r;
}

void showReglerHue(const ReglerHueRow &r, bool fromCore, double hue, bool keep)
{
    const QSignalBlocker block(r.slider);
    if (r.slider->property(kFromCore).toBool() != fromCore) {
        r.slider->setProperty(kFromCore, fromCore);
        r.slider->setRange(0, fromCore ? int(dss::kReglerFixedHueMax * kHalfSteps) : dss::kHueMax);
        r.slider->setPageStep(fromCore ? 10 * kHalfSteps : 10);
        r.slider->setTracking(!fromCore);
        keep = false; // anderer Bereich: alter Wert passt nicht mehr
    }
    if (!keep && !r.slider->isSliderDown())
        r.slider->setValue(int(std::lround(fromCore ? hue * kHalfSteps : hue)));
    r.value->setText(hueText(r.slider, r.slider->sliderPosition()));
}

void connectReglerHue(const ReglerHueRow &r, QObject *context, const std::function<void(int)> &sourceHue,
                      const std::function<void(double)> &coreHue)
{
    // Der Text folgt auch beim Ziehen ohne Meldung (fester Farbton meldet erst beim Loslassen).
    QObject::connect(r.slider, &QSlider::sliderMoved, context, [r](int value) {
        r.value->setText(hueText(r.slider, value));
    });
    QObject::connect(r.slider, &QSlider::valueChanged, context, [r, sourceHue, coreHue](int value) {
        r.value->setText(hueText(r.slider, value));
        if (r.slider->property(kFromCore).toBool())
            coreHue(double(value) / kHalfSteps);
        else
            sourceHue(value);
    });
}
