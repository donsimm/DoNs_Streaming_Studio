#include "backgroundproperties.h"

#include "panels.h"

#include <QGridLayout>
#include <QStackedWidget>

BackgroundPropertiesPage createBackgroundPage(QStackedWidget *pages)
{
    BackgroundPropertiesPage r;
    QGridLayout *g = nullptr;
    r.page = section(QStringLiteral("Hintergrund"), pages, &g);
    g->setColumnStretch(1, 1);
    g->setRowStretch(0, 1);
    pages->addWidget(r.page);
    return r;
}
