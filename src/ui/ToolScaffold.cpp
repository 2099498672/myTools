#include "ui/ToolScaffold.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

ToolScaffold::ToolScaffold(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_toolbar = new QWidget(this);
    m_toolbar->setObjectName(QStringLiteral("ToolBar"));
    m_toolbar->setAttribute(Qt::WA_StyledBackground, true);
    m_toolbar->setFixedHeight(38);
    m_toolbarLayout = new QHBoxLayout(m_toolbar);
    m_toolbarLayout->setContentsMargins(0, 0, 0, 0);
    m_toolbarLayout->setSpacing(6);
    layout->addWidget(m_toolbar);

    m_content = new QWidget(this);
    m_content->setObjectName(QStringLiteral("ToolContent"));
    m_contentLayout = new QVBoxLayout(m_content);
    m_contentLayout->setContentsMargins(0, 6, 0, 0);
    m_contentLayout->setSpacing(8);
    layout->addWidget(m_content, 1);

    m_footer = new QLabel(this);
    m_footer->setObjectName(QStringLiteral("ToolFooter"));
    m_footer->setFixedHeight(24);
    layout->addWidget(m_footer);
}

void ToolScaffold::setFooterText(const QString &text)
{
    if (m_footer)
        m_footer->setText(text);
}

void ToolScaffold::setToolbarVisible(bool visible)
{
    if (m_toolbar)
        m_toolbar->setVisible(visible);
}
