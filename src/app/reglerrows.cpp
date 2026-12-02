#include "reglerrows.h"

#include "panels.h"

#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSpinBox>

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

ReglerRows createReglerRows(QGridLayout *g, int row, bool withFixed, QWidget *page)
{
    ReglerRows r;
    r.choice = new QComboBox(page);
    r.choice->setAccessibleName(QStringLiteral("Farbe"));
    r.choice->addItem(QStringLiteral("Kanalpunkte"), int(dss::ReglerChoice::Points));
    r.choice->addItem(QStringLiteral("Automatisch"), int(dss::ReglerChoice::Auto));
    if (withFixed)
        r.choice->addItem(QStringLiteral("Fest"), int(dss::ReglerChoice::Fixed));
    r.choice->setToolTip(dss::reglerChoiceToolTip());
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
