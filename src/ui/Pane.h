#pragma once

#include <QHash>
#include <QWidget>
#include <QVector>
#include <QString>

class QStackedWidget;
class SvgButton;
class TabStrip;
class ToolPage;
class WorkspaceView;

class Pane : public QWidget {
    Q_OBJECT
public:
    struct Tab {
        ToolPage *page = nullptr;

        Tab() = default;
        explicit Tab(ToolPage *toolPage)
            : page(toolPage)
        {
        }
    };

    Pane(WorkspaceView *workspace, quint64 id, QWidget *parent = nullptr);
    ~Pane() override;

    static Pane *findById(quint64 id);

    quint64 id() const { return m_id; }
    WorkspaceView *workspace() const { return m_workspace; }
    int count() const { return int(m_tabs.size()); }
    bool isEmpty() const { return m_tabs.isEmpty(); }
    int currentIndex() const;
    QString currentToolId() const;
    QWidget *currentView() const;

    void addTab(ToolPage *page);
    void addExistingTab(Tab tab);
    void detachKeepAliveTabs();
    Tab takeTab(int index);
    void closeTab(int index);
    void setActiveTab(int index);
    bool hasTool(const QString &toolId) const;
    bool activateTool(const QString &toolId);
    void setPaneActive(bool active);
    void focusCurrentView();

    QSize minimumSizeHint() const override;

signals:
    void activated(Pane *pane);
    void becameEmpty(Pane *pane);
    void requestClose(Pane *pane);
    void requestNewTab(Pane *pane, const QString &toolId);
    void requestSplit(Pane *pane, Qt::Orientation orientation, const QString &toolId);
    void activeTitleChanged(const QString &title);
    void activeTabChanged(const QString &toolId);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void refreshStrip();
    void startTabDrag(int index);
    void installDropFilters(QWidget *root);
    void forgetLastActivePage(ToolPage *page);

    WorkspaceView *m_workspace = nullptr;
    quint64 m_id = 0;
    TabStrip *m_strip = nullptr;
    QStackedWidget *m_stack = nullptr;
    SvgButton *m_newTabButton = nullptr;
    SvgButton *m_splitButton = nullptr;
    SvgButton *m_closeButton = nullptr;
    QVector<Tab> m_tabs;
    QHash<QString, ToolPage *> m_lastActivePage;
};
