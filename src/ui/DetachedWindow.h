#pragma once

#include <QVector>
#include <QWidget>

#include "ui/Pane.h"

class WorkspaceView;
class QShowEvent;

class DetachedWindow : public QWidget {
    Q_OBJECT
public:
    explicit DetachedWindow(QWidget *parent = nullptr);

    void showTabs(QVector<Pane::Tab> tabs, int activeIndex,
                  const QPoint &globalPos, const QSize &preferredSize);
    bool hasTool(const QString &toolId) const;
    bool activateTool(const QString &toolId);
    void focusCurrentView();

protected:
    void showEvent(QShowEvent *event) override;

private:
    void applyDarkFrame();
    void updateWindowTitle(const QString &toolId);

    WorkspaceView *m_workspace = nullptr;
};
