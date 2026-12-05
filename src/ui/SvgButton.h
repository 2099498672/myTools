#pragma once

#include <QAbstractButton>
#include <QColor>
#include <QString>

class SvgButton : public QAbstractButton {
    Q_OBJECT
public:
    explicit SvgButton(const QString &iconName, QWidget *parent = nullptr);

    void setIconName(const QString &name);
    void setColors(const QColor &normal, const QColor &hover, const QColor &checked = QColor());
    void setDanger(bool danger);
    void setSquare(bool square);
    void setIconSize(int size);
    void setChromeStyle(bool chrome);

    QSize sizeHint() const override;

signals:
    void hoverChanged(bool hovered);

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QString m_iconName;
    QColor m_normal;
    QColor m_hover;
    QColor m_checked;
    bool m_danger = false;
    bool m_square = false;
    bool m_hovered = false;
    bool m_chrome = false;
    int m_iconSize = 18;
};
