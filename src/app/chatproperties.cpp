#include "chatproperties.h"

#include "panels.h"

#include <QGridLayout>
#include <QStackedWidget>

ChatPropertiesPage createChatPage(QStackedWidget *pages)
{
    ChatPropertiesPage r;
    QGridLayout *g = nullptr;
    r.page = section(QStringLiteral("Chat"), pages, &g);
    g->setColumnStretch(1, 1);
    g->setRowStretch(0, 1);
    pages->addWidget(r.page);
    return r;
}
