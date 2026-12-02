#include "colorareaproperties.h"

#include "panels.h"

#include <QGridLayout>
#include <QStackedWidget>

ColorAreaPropertiesPage createColorAreaPage(QStackedWidget *pages)
{
    ColorAreaPropertiesPage r;
    QGridLayout *g = nullptr;
    r.page = section(QStringLiteral("Farbfläche"), pages, &g);
    g->setColumnStretch(1, 1);
    g->setRowStretch(0, 1);
    pages->addWidget(r.page);
    return r;
}
