#pragma once

#include <QWidget>

#include "core/ToolRegistry.h"

inline constexpr char kToolCardMimeType[] = "application/x-mtool-card";

class QEnterEvent;
class QMouseEvent;
class QKeyEvent;
class QFocusEvent;
class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class QVariantAnimation;

class ToolCard : public QWidget {
    Q_OBJECT
public:
    static constexpr int CardWidth = 286;
    static constexpr int CardHeight = 124;
    static constexpr int ListHeight = 78;
    static bool s_dragActive;

    explicit ToolCard(const ToolInfo &info, QWidget *parent = nullptr);

    QString toolId() const { return m_info.id; }
    QString toolName() const { return m_info.name; }
    QString toolDescription() const { return m_info.description; }
    QString category() const { return m_info.category; }

    void setListMode(bool listMode);
    void setFavorite(bool favorite);
    bool isFavorite() const { return m_favorite; }
    void setReorderEnabled(bool enabled) { m_reorderEnabled = enabled; }
    void setDragActive(bool active);

signals:
    void activated(const QString &id);
    void favoriteToggled(const QString &id, bool favorite);
    void dragStarted(ToolCard *card);
    void dragFinished(bool accepted);

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void animateTo(qreal target);
    QRect starRect() const;
    QRect iconRect() const;

    ToolInfo m_info;
    QVariantAnimation *m_anim = nullptr;
    qreal m_hover = 0.0;
    bool m_listMode = false;
    bool m_favorite = false;
    bool m_starHover = false;
    QPoint m_pressPos;
    bool m_pressOnStar = false;
    bool m_dragging = false;
    bool m_suppressClick = false;
    bool m_reorderEnabled = false;
    bool m_focusRing = false;
    bool m_dragActive = false;
};

