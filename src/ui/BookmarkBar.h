#pragma once

#include <QFrame>
#include <QUrl>
#include <QVector>

class QHBoxLayout;
class QLabel;
class QMenu;
class QPushButton;
class QScrollArea;

struct BookmarkNode {
    enum class Type {
        Url,
        Folder,
    };

    Type type = Type::Url;
    QString name;
    QUrl url;
    QVector<BookmarkNode> children;
};

class BookmarkBar : public QFrame {
    Q_OBJECT
public:
    explicit BookmarkBar(QWidget *parent = nullptr);

    void setRoots(const QVector<BookmarkNode> &roots);

signals:
    void openRequested(const QUrl &url);
    void editRequested(const QVector<int> &path);
    void removeRequested(const QVector<int> &path);
    void newFolderRequested(const QVector<int> &parentPath);

private:
    void rebuild();
    QMenu *buildFolderMenu(const QVector<BookmarkNode> &nodes);
    void showFolderContextMenu(const QVector<int> &path, const QPoint &globalPos);
    QPushButton *createFolderChip(const BookmarkNode &node, const QVector<int> &path,
                                  bool otherRoot);

    QVector<BookmarkNode> m_roots;
    QHBoxLayout *m_layout = nullptr;
    QHBoxLayout *m_chipsLayout = nullptr;
    QLabel *m_empty = nullptr;
    QScrollArea *m_scroll = nullptr;
    QPushButton *m_otherChip = nullptr;
    QVector<QMenu *> m_menus;
};
