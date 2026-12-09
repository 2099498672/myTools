#pragma once

#include <QWidget>
#include <QPointer>

#include <functional>

#include "ui/Pane.h"

class QSplitter;
class QVBoxLayout;
class QMimeData;
class DropOverlay;
class QDragEnterEvent;
class QDragMoveEvent;
class QDragLeaveEvent;
class QDropEvent;

inline constexpr char kTabMimeType[] = "application/x-mytool-tab";
inline constexpr char kPaneMimeType[] = "application/x-mytool-pane";

class WorkspaceView : public QWidget {
    Q_OBJECT
public:
    explicit WorkspaceView(QWidget *parent = nullptr);
    ~WorkspaceView() override;

    void openTool(const QString &toolId);
    QWidget *openToolNewTab(const QString &toolId,
                            const std::function<void(QWidget *)> &initialize = {});
    QWidget *openToolNewTabInPane(Pane *pane, const QString &toolId,
                                  const std::function<void(QWidget *)> &initialize = {});
    void openHome(QWidget *homeView);
    void openNewHomeTab(QWidget *homeView);
    void openWidgetTool(const QString &id, const QString &title, const QString &icon,
                        QWidget *view, bool scrollable = false);
    void adoptTabs(QVector<Pane::Tab> tabs, int activeIndex);
    bool activateTool(const QString &toolId);
    bool activateHome();
    void setHomeFactory(std::function<QWidget *()> factory);
    void addToolToPane(Pane *pane, const QString &toolId);
    void splitActive(Qt::Orientation orientation, bool newFirst = false);
    void closeTabInActivePane();
    void closeActivePane();

    Pane *activePane() const { return m_activePane; }
    bool isHomeActive() const;
    QString activeToolId() const;
    bool isEmpty() const { return m_root == nullptr; }

    void showDropPreview(Pane *target, const QPoint &pos, const QMimeData *mime);
    void hideDropPreview(Pane *target = nullptr);
    void handleDrop(Pane *target, const QPoint &pos, const QMimeData *mime);

    bool shouldTearOffAt(const QPoint &globalPos) const;
    void tearOffTab(Pane *source, int index, const QPoint &globalPos);
    void tearOffPane(Pane *source, const QPoint &globalPos);
    void closePaneIfEmpty(Pane *pane);

signals:
    void empty();
    void activeToolChanged(const QString &toolId);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    enum class Zone { None, Left, Right, Top, Bottom, Center };

    struct Node {
        enum Type { PaneType, SplitType };

        Type type = PaneType;
        Node *parent = nullptr;
        Pane *pane = nullptr;
        Qt::Orientation orientation = Qt::Horizontal;
        Node *first = nullptr;
        Node *second = nullptr;
        QSplitter *splitter = nullptr;
    };

    Pane *createPane();
    Node *makePaneNode(Pane *pane);
    Node *findNode(Pane *pane) const;
    Node *findNodeRec(Node *node, Pane *pane) const;
    Pane *findFirstPane(Node *node) const;
    Pane *findPaneById(quint64 id) const;
    Pane *findPaneByIdRec(Node *node, quint64 id) const;

    void replaceChild(Node *parent, Node *oldChild, Node *newChild);
    QWidget *rootWidget() const;

    bool canSplit(Pane *pane, Qt::Orientation orientation) const;
    bool splitPaneWidget(Pane *target, Qt::Orientation orientation, bool newFirst, Pane *newPane);
    void splitPaneWithTool(Pane *pane, Qt::Orientation orientation, bool newFirst,
                           const QString &toolId);
    void splitPaneWithHomeTab(Pane *pane, Qt::Orientation orientation, bool newFirst);
    void splitPaneWithTab(Pane *pane, Qt::Orientation orientation, bool newFirst, Pane::Tab tab);

    void setActivePane(Pane *pane);
    void closePane(Pane *pane);
    void closePaneNow(Pane *pane);
    void handlePaneDrop(Pane *target, const QPoint &pos, const QMimeData *mime);
    bool canAcceptWorkspaceDrop(const QMimeData *mime) const;
    void showWorkspaceDropPreview();
    void clearWorkspaceDropPreview();
    void scheduleEmptyPaneCleanup();
    void cleanupEmptyPanes();
    void applySplitSizes(QSplitter *splitter);

    static Zone zoneAt(const QPoint &pos, const QSize &size);

    QVBoxLayout *m_layout = nullptr;
    Node *m_root = nullptr;
    QPointer<Pane> m_activePane;
    DropOverlay *m_overlay = nullptr;
    QPointer<Pane> m_previewPane;
    Zone m_previewZone = Zone::None;
    std::function<QWidget *()> m_homeFactory;
};
