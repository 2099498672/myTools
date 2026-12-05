#pragma once

#include <QWidget>
#include <QVector>
#include <QStringList>

class QVariantAnimation;

class TabStrip : public QWidget {
    Q_OBJECT
public:    explicit TabStrip(QWidget *parent = nullptr);

    void setTabs(const QStringList &titles, const QStringList &icons, int activeIndex);
    void setActiveIndex(int index);
    int activeIndex() const { return m_active; }
    void setPaneActive(bool active);
    void endDrag();

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void tabActivated(int index);
    void tabCloseRequested(int index);
    void dragStarted(int index);
    void emptyDragStarted(const QPoint &globalPos);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    struct TabGeometry {
        QRect rect;
        QRect closeRect;
    };

    void relayout();
    int tabAt(const QPoint &pos) const;
    void updateHover(const QPoint &pos);
    void animateIndicatorTo(const QRect &tabRect);

    QStringList m_titles;
    QStringList m_icons;
    QVector<TabGeometry> m_geometries;
    int m_active = -1;
    int m_hover = -1;
    int m_closeHover = -1;
    bool m_paneActive = false;

    qreal m_indicatorLeft = 0.0;
    qreal m_indicatorWidth = 0.0;
    bool m_indicatorReady = false;
    QVariantAnimation *m_indicatorAnimation = nullptr;

    QPoint m_pressPos;
    int m_pressIndex = -1;
    bool m_dragging = false;
    bool m_emptyDragCandidate = false;
    QPoint m_emptyDragStart;
};
