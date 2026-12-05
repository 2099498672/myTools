#include "ui/SettingsPage.h"

#include "ui/RoundedComboBox.h"

#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QSettings>
#include <QVBoxLayout>

SettingsPage::SettingsPage(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("SettingsPage"));

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(28, 24, 28, 24);
    outer->setSpacing(6);

    auto *title = new QLabel(QStringLiteral("设置"), this);
    title->setObjectName(QStringLiteral("SettingsTitle"));
    outer->addWidget(title);

    auto *subtitle = new QLabel(QStringLiteral("窗口与交互"), this);
    subtitle->setObjectName(QStringLiteral("SettingsSubtitle"));
    outer->addWidget(subtitle);
    outer->addSpacing(14);

    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("SettingsCard"));
    card->setAttribute(Qt::WA_StyledBackground, true);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(18, 16, 18, 16);
    cardLayout->setSpacing(10);

    auto *section = new QLabel(QStringLiteral("窗口"), card);
    section->setObjectName(QStringLiteral("SettingsSection"));
    cardLayout->addWidget(section);

    auto *row = new QHBoxLayout;
    row->setContentsMargins(0, 2, 0, 0);
    row->setSpacing(16);
    auto *label = new QLabel(QStringLiteral("关闭主窗口时"), card);
    label->setObjectName(QStringLiteral("SettingsLabel"));
    row->addWidget(label);
    row->addStretch(1);

    m_closeAction = new RoundedComboBox(card);
    m_closeAction->addItem(QStringLiteral("最小化到系统托盘"));
    m_closeAction->addItem(QStringLiteral("退出程序"));
    m_closeAction->setMinimumWidth(250);
    m_closeAction->setFixedHeight(32);

    const bool toTray = QSettings()
                            .value(QStringLiteral("window/closeAction"),
                                   QStringLiteral("tray"))
                            .toString()
        != QStringLiteral("close");
    m_closeAction->setCurrentIndex(toTray ? 0 : 1);
    row->addWidget(m_closeAction);
    cardLayout->addLayout(row);

    auto *note = new QLabel(
        QStringLiteral("点击主窗口右上角 X 时执行。选择会自动保存。"), card);
    note->setObjectName(QStringLiteral("SettingsNote"));
    note->setWordWrap(true);
    cardLayout->addWidget(note);

    outer->addWidget(card);
    outer->addStretch(1);

    connect(m_closeAction, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int index) {
                const bool toTray = index == 0;
                QSettings().setValue(QStringLiteral("window/closeAction"),
                                     toTray ? QStringLiteral("tray")
                                            : QStringLiteral("close"));
                emit closeActionChanged(toTray);
            });
}
