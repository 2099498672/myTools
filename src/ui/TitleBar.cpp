#include "ui/TitleBar.h"

#include "ui/IconFactory.h"
#include "ui/LogoWidget.h"
#include "ui/SvgButton.h"

#include <QAbstractButton>
#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QTimer>
#include <QWindow>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <windowsx.h>
#endif

namespace {

class TitleControls : public QWidget {
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent *event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.fillRect(rect(), QColor(QStringLiteral("#000000")));
        painter.setPen(QColor(255, 255, 255, 17));
        painter.drawLine(0, height() - 1, width(), height() - 1);
    }
};

} // namespace

TitleBar::TitleBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("TitleBar"));

    m_chromeTipTimer = new QTimer(this);
    m_chromeTipTimer->setSingleShot(true);
    m_chromeTipTimer->setInterval(420);
    connect(m_chromeTipTimer, &QTimer::timeout, this, [this] {
        if (!m_chromeTipAnchor)
            return;

        QWidget *host = window();
        if (!m_chromeTip) {
            m_chromeTip = new QLabel(host);
            m_chromeTip->setObjectName(QStringLiteral("ChromeTip"));
            m_chromeTip->setAttribute(Qt::WA_TransparentForMouseEvents);
            m_chromeTip->setAttribute(Qt::WA_ShowWithoutActivating);
            m_chromeTip->setAttribute(Qt::WA_StyledBackground, true);
            m_chromeTip->setAlignment(Qt::AlignCenter);
            m_chromeTip->setStyleSheet(QStringLiteral(
                "QLabel#ChromeTip {"
                " background: #151a1c;"
                " color: #dbe6e0;"
                " border: 1px solid rgba(255, 255, 255, 0.12);"
                " border-radius: 7px;"
                " padding: 5px 9px;"
                " font-size: 11px;"
                " }"));
        }

        QWidget *anchor = m_chromeTipAnchor;
        m_chromeTip->setText(anchor->property("chromeTipText").toString());
        m_chromeTip->adjustSize();

        const QPoint bottom =
            anchor->mapTo(host, QPoint(anchor->width() / 2, anchor->height()));
        int x = bottom.x() - m_chromeTip->width() / 2;
        int y = bottom.y() + 5;
        x = qBound(8, x, host->width() - m_chromeTip->width() - 8);
        y = qMin(y, host->height() - m_chromeTip->height() - 8);
        m_chromeTip->move(x, y);
        m_chromeTip->raise();
        m_chromeTip->show();
    });
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedHeight(42);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(14, 0, 8, 0);
    layout->setSpacing(16);

    auto *brand = new QHBoxLayout;
    brand->setSpacing(9);
    auto *logo = new LogoWidget(this);
    logo->setFixedSize(22, 22);
    logo->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto *name = new QLabel(QStringLiteral("mTools"), this);
    name->setObjectName(QStringLiteral("BrandName"));
    name->setAttribute(Qt::WA_TransparentForMouseEvents);
    brand->addWidget(logo);
    brand->addWidget(name);
    layout->addLayout(brand);
    layout->addStretch(1);

    auto *hint = new QPushButton(this);
    hint->setObjectName(QStringLiteral("CommandHint"));
    hint->setCursor(Qt::PointingHandCursor);
    hint->setFixedSize(300, 30);
    m_hint = hint;
    auto *hintLayout = new QHBoxLayout(hint);
    hintLayout->setContentsMargins(11, 0, 10, 0);
    hintLayout->setSpacing(8);
    auto *searchIcon = new QLabel(hint);
    searchIcon->setObjectName(QStringLiteral("CommandHintIcon"));
    searchIcon->setFixedSize(13, 13);
    searchIcon->setPixmap(IconFactory::pixmap(QStringLiteral("search"),
                                              QColor(QStringLiteral("#69756f")),
                                              13, devicePixelRatioF()));
    searchIcon->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto *hintText = new QLabel(QStringLiteral("搜索工具或命令…"), hint);
    hintText->setObjectName(QStringLiteral("CommandHintText"));
    hintText->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto *kbd = new QLabel(QStringLiteral("Ctrl K"), hint);
    kbd->setObjectName(QStringLiteral("Kbd"));
    kbd->setAttribute(Qt::WA_TransparentForMouseEvents);
    hintLayout->addWidget(searchIcon);
    hintLayout->addWidget(hintText);
    hintLayout->addStretch(1);
    hintLayout->addWidget(kbd);
    connect(hint, &QPushButton::clicked, this, &TitleBar::commandPaletteRequested);
    layout->addWidget(hint);
    layout->addStretch(1);

    auto *minButton = new SvgButton(QStringLiteral("min"), this);
    minButton->setObjectName(QStringLiteral("ChromeButton"));
    minButton->setFixedSize(46, 42);
    minButton->setSquare(true);
    minButton->setChromeStyle(true);
    minButton->setIconSize(14);
    installChromeTip(minButton, QStringLiteral("最小化"));
    connect(minButton, &SvgButton::clicked, this, &TitleBar::minimizeRequested);

    m_maxButton = new SvgButton(QStringLiteral("max"), this);
    m_maxButton->setObjectName(QStringLiteral("ChromeButton"));
    m_maxButton->setFixedSize(46, 42);
    m_maxButton->setSquare(true);
    m_maxButton->setChromeStyle(true);
    m_maxButton->setIconSize(14);
    installChromeTip(m_maxButton, QStringLiteral("最大化"));
    connect(m_maxButton, &SvgButton::clicked, this, &TitleBar::maximizeRequested);

    m_closeButton = new SvgButton(QStringLiteral("close"), this);
    m_closeButton->setObjectName(QStringLiteral("ChromeButton"));
    m_closeButton->setFixedSize(46, 42);
    m_closeButton->setSquare(true);
    m_closeButton->setChromeStyle(true);
    m_closeButton->setIconSize(14);
    m_closeButton->setDanger(true);
    installChromeTip(m_closeButton, QStringLiteral("关闭"));
    connect(m_closeButton, &SvgButton::clicked, this, &TitleBar::closeRequested);

    auto *controls = new TitleControls(this);
    auto *controlsLayout = new QHBoxLayout(controls);
    controlsLayout->setContentsMargins(0, 0, 0, 0);
    controlsLayout->setSpacing(0);
    controlsLayout->addWidget(minButton);
    controlsLayout->addWidget(m_maxButton);
    controlsLayout->addWidget(m_closeButton);
    layout->addWidget(controls);
}

void TitleBar::setCloseActionHint(bool toTray)
{
    if (!m_closeButton)
        return;
    const QString tip = toTray ? QStringLiteral("最小化到系统托盘")
                               : QStringLiteral("关闭");
    m_closeButton->setToolTip(tip);
    m_closeButton->setProperty("chromeTipText", tip);
    m_closeButton->setAccessibleName(tip);
}

void TitleBar::setMaximized(bool maximized)
{
    const QString tip = maximized ? QStringLiteral("还原") : QStringLiteral("最大化");
    m_maxButton->setIconName(maximized ? QStringLiteral("restore") : QStringLiteral("max"));
    m_maxButton->setProperty("chromeTipText", tip);
    m_maxButton->setAccessibleName(tip);
    hideChromeTip();
}

void TitleBar::installChromeTip(SvgButton *button, const QString &text)
{
    button->setProperty("chromeTipText", text);
    button->setAccessibleName(text);
    connect(button, &SvgButton::hoverChanged, this, [this, button](bool hovered) {
        if (!hovered) {
            if (m_chromeTipAnchor == button)
                hideChromeTip();
            return;
        }
        m_chromeTipAnchor = button;
        m_chromeTipTimer->start();
    });
    connect(button, &SvgButton::pressed, this, &TitleBar::hideChromeTip);
}

void TitleBar::hideChromeTip()
{
    if (m_chromeTipTimer)
        m_chromeTipTimer->stop();
    if (m_chromeTip)
        m_chromeTip->hide();
    m_chromeTipAnchor = nullptr;
}

QRect TitleBar::commandHintGlobalRect() const
{
    if (!m_hint)
        return QRect(mapToGlobal(QPoint(width() / 2 - 150, 6)), QSize(300, 30));
    return QRect(m_hint->mapToGlobal(QPoint(0, 0)), m_hint->size());
}

bool TitleBar::isInteractiveChild(const QPoint &localPos) const
{
    QWidget *child = childAt(localPos);
    for (QWidget *widget = child; widget && widget != this; widget = widget->parentWidget()) {
        if (qobject_cast<QAbstractButton *>(widget))
            return true;
    }
    return false;
}

void TitleBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton
        && !isInteractiveChild(event->position().toPoint())) {
        m_dragStart = event->globalPosition().toPoint();
        m_dragCandidate = true;
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void TitleBar::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragCandidate && (event->buttons() & Qt::LeftButton)) {
        if ((event->globalPosition().toPoint() - m_dragStart).manhattanLength()
            >= QApplication::startDragDistance()) {
            m_dragCandidate = false;
            event->accept();
#ifdef Q_OS_WIN
            HWND hwnd = reinterpret_cast<HWND>(window()->winId());
            const QPoint global = event->globalPosition().toPoint();
            ReleaseCapture();
            SendMessage(hwnd, WM_NCLBUTTONDOWN, HTCAPTION,
                        MAKELPARAM(global.x(), global.y()));
#else
            if (QWindow *handle = window()->windowHandle())
                handle->startSystemMove();
#endif
            return;
        }
    }
    QWidget::mouseMoveEvent(event);
}

void TitleBar::mouseReleaseEvent(QMouseEvent *event)
{
    m_dragCandidate = false;
    QWidget::mouseReleaseEvent(event);
}

void TitleBar::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton
        && !isInteractiveChild(event->position().toPoint())) {
        emit maximizeRequested();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}
