#include "ui/StatusBar.h"

#include "ui/IconFactory.h"

#include <QHBoxLayout>
#include <QLabel>

namespace {

QLabel *iconLabel(const QString &icon, const QColor &color, QWidget *parent, int size = 12)
{
    auto *label = new QLabel(parent);
    label->setPixmap(IconFactory::pixmap(icon, color, size, parent->devicePixelRatioF()));
    label->setFixedSize(size, size);
    return label;
}

} // namespace

StatusBar::StatusBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("StatusBar"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedHeight(30);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(13, 0, 13, 0);
    layout->setSpacing(16);

    auto *branchIcon = iconLabel(QStringLiteral("branch"), QColor(QStringLiteral("#8B97A6")), this);
    auto *branchLabel = new QLabel(QStringLiteral("main"), this);
    branchLabel->setObjectName(QStringLiteral("StatusStrong"));
    auto *branchBox = new QWidget(this);
    auto *branchLayout = new QHBoxLayout(branchBox);
    branchLayout->setContentsMargins(0, 0, 0, 0);
    branchLayout->setSpacing(6);
    branchLayout->addWidget(branchIcon);
    branchLayout->addWidget(branchLabel);
    layout->addWidget(branchBox);
    m_branch = branchLabel;

    auto *pathIcon = iconLabel(QStringLiteral("folder"), QColor(QStringLiteral("#5D6878")), this);
    auto *pathLabel = new QLabel(QStringLiteral("D:\\work\\mytool"), this);
    pathLabel->setObjectName(QStringLiteral("StatusText"));
    auto *pathBox = new QWidget(this);
    auto *pathLayout = new QHBoxLayout(pathBox);
    pathLayout->setContentsMargins(0, 0, 0, 0);
    pathLayout->setSpacing(6);
    pathLayout->addWidget(pathIcon);
    pathLayout->addWidget(pathLabel);
    layout->addWidget(pathBox);
    m_path = pathLabel;

    auto *encoding = new QLabel(QStringLiteral("UTF-8"), this);
    encoding->setObjectName(QStringLiteral("StatusText"));
    layout->addWidget(encoding);

    layout->addStretch(1);
}

void StatusBar::setBranch(const QString &branch)
{
    if (m_branch)
        m_branch->setText(branch);
}

void StatusBar::setPath(const QString &path)
{
    if (m_path)
        m_path->setText(path);
}

void StatusBar::showMessage(const QString &message)
{
    Q_UNUSED(message);
}
