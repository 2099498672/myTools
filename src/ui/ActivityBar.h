#pragma once

#include <QVector>
#include <QWidget>

class QMouseEvent;
class QPainter;
class QResizeEvent;

class ActivityBar : public QWidget {
    Q_OBJECT
public:
    explicit ActivityBar(QWidget *parent = nullptr);

    void setActive(const QString &id);
    void setItemTip(const QString &id, const QString &tip);

signals:
    void actionTriggered(const QString &id);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    struct Item {
        QString id;
        QString icon;
        QString tip;
        bool checkable = false;
        bool separator = false;
        QRect rect;
    };

    void relayout();
    int itemAt(const QPoint &pos) const;
    void paintItem(QPainter &painter, const Item &item, bool hover) const;

    QVector<Item> m_top;
    QVector<Item> m_bottom;
    QString m_active = QStringLiteral("home");
    int m_hover = -1;
};
