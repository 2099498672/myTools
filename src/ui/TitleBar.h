#pragma once

#include <QPoint>
#include <QRect>
#include <QWidget>

class QAbstractButton;
class QLabel;
class QMouseEvent;
class QPushButton;
class QTimer;
class SvgButton;

class TitleBar : public QWidget {
    Q_OBJECT
public:
    explicit TitleBar(QWidget *parent = nullptr);

    void setMaximized(bool maximized);
    void setCloseActionHint(bool toTray);
    QRect commandHintGlobalRect() const;

signals:
    void commandPaletteRequested();
    void minimizeRequested();
    void maximizeRequested();
    void closeRequested();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    bool isInteractiveChild(const QPoint &localPos) const;
    void installChromeTip(SvgButton *button, const QString &text);
    void hideChromeTip();

    QPushButton *m_hint = nullptr;
    SvgButton *m_maxButton = nullptr;
    SvgButton *m_closeButton = nullptr;
    QLabel *m_chromeTip = nullptr;
    QTimer *m_chromeTipTimer = nullptr;
    QWidget *m_chromeTipAnchor = nullptr;
    QPoint m_dragStart;
    bool m_dragCandidate = false;
};
