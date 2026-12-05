#include "ui/StatusBar.h"

#include "ui/IconFactory.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QTime>
#include <QTimer>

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
    , m_defaultLink(QStringLiteral("联动：资源管理器 ⇄ 终端"))
{
    setObjectName(QStringLiteral("StatusBar"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedHeight(30);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(13, 0, 13, 0);
    layout->setSpacing(16);

    auto *branchIcon = iconLabel(QStringLiteral("branch"), QColor(QStringLiteral("#8B948F")), this);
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

    auto *pathIcon = iconLabel(QStringLiteral("folder"), QColor(QStringLiteral("#5C6561")), this);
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

    auto *linkChip = makeChip(QStringLiteral("link"), m_defaultLink,
                              QStringLiteral("LinkChip"), &m_message);
    layout->addWidget(linkChip);

    auto *sshChip = new QWidget(this);
    sshChip->setObjectName(QStringLiteral("StatusChip"));
    auto *sshLayout = new QHBoxLayout(sshChip);
    sshLayout->setContentsMargins(0, 0, 0, 0);
    sshLayout->setSpacing(6);
    auto *sshDot = new QLabel(QStringLiteral("●"), sshChip);
    sshDot->setObjectName(QStringLiteral("StatusDot"));
    auto *sshText = new QLabel(QStringLiteral("SSH prod-01"), sshChip);
    sshText->setObjectName(QStringLiteral("StatusText"));
    sshLayout->addWidget(sshDot);
    sshLayout->addWidget(sshText);
    layout->addWidget(sshChip);

    auto *serialChip = new QWidget(this);
    serialChip->setObjectName(QStringLiteral("StatusChip"));
    auto *serialLayout = new QHBoxLayout(serialChip);
    serialLayout->setContentsMargins(0, 0, 0, 0);
    serialLayout->setSpacing(6);
    auto *serialDot = new QLabel(QStringLiteral("●"), serialChip);
    serialDot->setObjectName(QStringLiteral("StatusDot"));
    auto *serialText = new QLabel(QStringLiteral("COM3 115200"), serialChip);
    serialText->setObjectName(QStringLiteral("StatusText"));
    serialLayout->addWidget(serialDot);
    serialLayout->addWidget(serialText);
    layout->addWidget(serialChip);

    auto *bellIcon = iconLabel(QStringLiteral("bell"), QColor(QStringLiteral("#5C6561")), this);
    auto *bellText = new QLabel(QStringLiteral("2"), this);
    bellText->setObjectName(QStringLiteral("StatusText"));
    auto *bellBox = new QWidget(this);
    auto *bellLayout = new QHBoxLayout(bellBox);
    bellLayout->setContentsMargins(0, 0, 0, 0);
    bellLayout->setSpacing(6);
    bellLayout->addWidget(bellIcon);
    bellLayout->addWidget(bellText);
    layout->addWidget(bellBox);

    m_clock = new QLabel(this);
    m_clock->setObjectName(QStringLiteral("StatusText"));
    layout->addWidget(m_clock);

    m_clockTimer = new QTimer(this);
    connect(m_clockTimer, &QTimer::timeout, this, [this] {
        m_clock->setText(QTime::currentTime().toString(QStringLiteral("HH:mm:ss")));
    });
    m_clockTimer->start(1000);
    m_clock->setText(QTime::currentTime().toString(QStringLiteral("HH:mm:ss")));

    m_messageTimer = new QTimer(this);
    m_messageTimer->setSingleShot(true);
    connect(m_messageTimer, &QTimer::timeout, this, [this] {
        if (m_message)
            m_message->setText(m_defaultLink);
    });
}

QWidget *StatusBar::makeItem(const QString &icon, QLabel **textLabel, const QString &text,
                             const QString &objectName)
{
    auto *box = new QWidget(this);
    auto *layout = new QHBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    layout->addWidget(iconLabel(icon, QColor(QStringLiteral("#5C6561")), this));
    auto *label = new QLabel(text, box);
    label->setObjectName(objectName);
    layout->addWidget(label);
    if (textLabel)
        *textLabel = label;
    return box;
}

QWidget *StatusBar::makeChip(const QString &icon, const QString &text, const QString &objectName,
                             QLabel **textLabel)
{
    auto *chip = new QWidget(this);
    chip->setObjectName(objectName);
    auto *layout = new QHBoxLayout(chip);
    layout->setContentsMargins(7, 0, 7, 0);
    layout->setSpacing(6);
    layout->addWidget(iconLabel(icon, QColor(QStringLiteral("#7BD3AC")), this));
    auto *label = new QLabel(text, chip);
    label->setObjectName(QStringLiteral("LinkText"));
    layout->addWidget(label);
    if (textLabel)
        *textLabel = label;
    return chip;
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
    if (!m_message)
        return;
    if (message.isEmpty()) {
        m_message->setText(m_defaultLink);
        return;
    }
    m_message->setText(message);
    m_messageTimer->start(3000);
}
