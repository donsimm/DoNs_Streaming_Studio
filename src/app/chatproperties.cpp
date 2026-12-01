#include "chatproperties.h"

#include "overlay.h"
#include "panels.h"
#include "windowedit.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QGridLayout>
#include <QIcon>
#include <QLabel>
#include <QPixmap>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QToolButton>

namespace {

// Zahlenfeld wie pixelBox in docks.cpp (Suffix mit Leerzeichen, keepValueVisible, ohne
// keyboardTracking); docks.cpp bleibt in Spur A unverändert (Plan P16, Abschnitt 8.2).
// https://doc.qt.io/qt-6.8/qabstractspinbox.html#keyboardTracking-prop
QSpinBox *numberBox(int minimum, int maximum, const QString &suffix, QWidget *parent)
{
    auto *spin = new QSpinBox(parent);
    keepValueVisible(spin);
    spin->setRange(minimum, maximum);
    spin->setSuffix(suffix);
    spin->setKeyboardTracking(false);
    return spin;
}

void setSpin(QSpinBox *spin, int value, bool pending)
{
    const QSignalBlocker block(spin);
    if (!pending && spin->value() != value)
        spin->setValue(value);
}

// «1 Nachricht» im Singular, wie chatSourceNowText; setValue unter QSignalBlocker meldet
// valueChanged nicht, darum ruft showChatProperties dies selbst auf.
void setMessagesSuffix(QSpinBox *spin, int value)
{
    spin->setSuffix(value == 1 ? QStringLiteral(" Nachricht") : QStringLiteral(" Nachrichten"));
}

void setBox(QCheckBox *box, bool value, bool pending)
{
    const QSignalBlocker block(box);
    if (!pending)
        box->setChecked(value);
}

} // namespace

ChatPropertiesPage createChatPage(QStackedWidget *pages)
{
    ChatPropertiesPage r;
    QGridLayout *g = nullptr;
    r.page = section(QStringLiteral("Chat"), pages, &g);
    r.platforms = new QComboBox(r.page);
    r.platforms->setAccessibleName(QStringLiteral("Plattform"));
    r.platforms->addItem(QStringLiteral("Twitch und YouTube"), int(dss::ChatPlatforms::Both));
    r.platforms->addItem(QStringLiteral("Nur Twitch"), int(dss::ChatPlatforms::Twitch));
    r.platforms->addItem(QStringLiteral("Nur YouTube"), int(dss::ChatPlatforms::YouTube));
    // Die Schriften setzt der Kern beim Hinzufügen (Be Vietnam Pro in media/); keine Auswahl
    r.font = new QLabel(QStringLiteral("Be Vietnam Pro"), r.page);
    r.font->setTextFormat(Qt::PlainText);
    r.fontSize = numberBox(dss::kChatFontSizeMin, dss::kChatFontSizeMax, QStringLiteral(" px"), r.page);
    r.fontSize->setAccessibleName(QStringLiteral("Grösse"));
    // Der kleinste Wert steht für «kein Höchstwert» bzw. «nie» (wie «Standard» im Dialog
    // «Kamera einrichten»)
    r.maxMessages = numberBox(0, dss::kChatMaxMessagesMax, QStringLiteral(" Nachrichten"), r.page);
    r.maxMessages->setSpecialValueText(QStringLiteral("so viele wie passen"));
    setMessagesSuffix(r.maxMessages, r.maxMessages->value());
    QObject::connect(r.maxMessages, &QSpinBox::valueChanged, r.maxMessages,
                     [box = r.maxMessages](int value) { setMessagesSuffix(box, value); });
    r.maxMessages->setAccessibleName(QStringLiteral("Höchstens"));
    r.fadeAfter = numberBox(0, dss::kChatFadeAfterMax, QStringLiteral(" s"), r.page);
    r.fadeAfter->setSpecialValueText(QStringLiteral("nie"));
    r.fadeAfter->setAccessibleName(QStringLiteral("Ausblenden nach"));
    r.textColor = new QToolButton(r.page);
    r.textColor->setObjectName(QStringLiteral("colorButton"));
    r.textColor->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    r.textColor->setAccessibleName(QStringLiteral("Textfarbe"));
    r.textColor->setToolTip(QStringLiteral("Farbe mit Deckkraft wählen"));
    r.shadow = new QCheckBox(QStringLiteral("Schatten"), r.page);
    r.platformIcon = new QCheckBox(QStringLiteral("Plattform-Symbol"), r.page);
    r.platformIcon->setToolTip(QStringLiteral("Symbol der Plattform vor dem Namen"));
    r.now = new QLabel(r.page);
    r.now->setTextFormat(Qt::PlainText);

    g->addWidget(new QLabel(QStringLiteral("Plattform"), r.page), 0, 0);
    g->addWidget(r.platforms, 0, 1);
    g->addWidget(new QLabel(QStringLiteral("Schrift"), r.page), 1, 0);
    g->addWidget(r.font, 1, 1);
    g->addWidget(new QLabel(QStringLiteral("Grösse"), r.page), 2, 0);
    g->addWidget(r.fontSize, 2, 1);
    g->addWidget(new QLabel(QStringLiteral("Höchstens"), r.page), 3, 0);
    g->addWidget(r.maxMessages, 3, 1);
    g->addWidget(new QLabel(QStringLiteral("Ausblenden nach"), r.page), 4, 0);
    g->addWidget(r.fadeAfter, 4, 1);
    g->addWidget(new QLabel(QStringLiteral("Textfarbe"), r.page), 5, 0);
    g->addWidget(r.textColor, 5, 1, Qt::AlignLeft);
    // Kästchen über alle Spalten: Ihre Breite bestimmt nicht die Spalte der Beschriftungen.
    g->addWidget(r.shadow, 6, 0, 1, 3);
    g->addWidget(r.platformIcon, 7, 0, 1, 3);
    g->addWidget(new QLabel(QStringLiteral("Jetzt"), r.page), 8, 0);
    g->addWidget(r.now, 8, 1);
    g->setColumnStretch(1, 1);
    g->setRowStretch(9, 1);

    // Feste Namen für den Test des Fensters (tst_fensterbearbeiten)
    r.platforms->setObjectName(QStringLiteral("chatPlatforms"));
    r.font->setObjectName(QStringLiteral("chatFont"));
    r.fontSize->setObjectName(QStringLiteral("chatFontSize"));
    r.maxMessages->setObjectName(QStringLiteral("chatMaxMessages"));
    r.fadeAfter->setObjectName(QStringLiteral("chatFadeAfter"));
    r.shadow->setObjectName(QStringLiteral("chatShadow"));
    r.platformIcon->setObjectName(QStringLiteral("chatPlatformIcon"));
    r.now->setObjectName(QStringLiteral("chatNow"));
    setChatPageEnabled(r, false); // alle Felder beginnen ausgegraut (docks.h)
    pages->addWidget(r.page);
    return r;
}

void showChatProperties(const ChatPropertiesPage &page, const dss::ChatProperties &chat,
                        const std::function<bool(const QString &)> &pending)
{
    {
        const QSignalBlocker block(page.platforms);
        if (!pending(QStringLiteral("chatPlatforms")))
            page.platforms->setCurrentIndex(page.platforms->findData(int(chat.platforms)));
    }
    setSpin(page.fontSize, chat.fontSize, pending(QStringLiteral("chatFontSize")));
    setSpin(page.maxMessages, chat.maxMessages, pending(QStringLiteral("chatMaxMessages")));
    setMessagesSuffix(page.maxMessages, page.maxMessages->value());
    setSpin(page.fadeAfter, chat.fadeAfterS, pending(QStringLiteral("chatFadeAfterS")));
    int r = 0, g = 0, b = 0, a = 0;
    dss::colorParts(chat.textColor, &r, &g, &b, &a);
    QPixmap swatch(14, 14);
    swatch.fill(QColor(r, g, b, a));
    page.textColor->setIcon(QIcon(swatch));
    page.textColor->setText(chat.textColor);
    setBox(page.shadow, chat.shadow, pending(QStringLiteral("chatShadow")));
    setBox(page.platformIcon, chat.platformIcon, pending(QStringLiteral("chatPlatformIcon")));
}

void setChatPageEnabled(const ChatPropertiesPage &page, bool enabled)
{
    for (QWidget *w : std::initializer_list<QWidget *>{page.platforms, page.font, page.fontSize,
                                                       page.maxMessages, page.fadeAfter,
                                                       page.textColor, page.shadow,
                                                       page.platformIcon})
        w->setEnabled(enabled);
}
