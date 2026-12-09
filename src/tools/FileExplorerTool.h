#pragma once

#include <QWidget>
#include <QStringList>

class QEvent;
class QFileSystemModel;
class QTreeView;
class QListWidget;
class QLineEdit;
class SvgButton;
class ToolScaffold;
class QModelIndex;

struct ToolInfo;

class FileExplorerTool : public QWidget {
    Q_OBJECT
public:
    explicit FileExplorerTool(QWidget *parent = nullptr, bool pickerMode = false,
                              const QStringList &nameFilters = {});

    void setInitialDirectory(const QString &path);
    void setInitialFile(const QString &path);
    QString selectedPath() const;

signals:
    void fileActivated(const QString &path);
    void selectionChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void addPlace(const QString &title, const QString &path, const QString &icon);
    void navigateTo(const QString &path, bool addHistory = true);
    void goBack();
    void goForward();
    void goUp();
    void refreshView();
    void openIndex(const QModelIndex &index);
    void showContextMenu(const QPoint &pos);
    void openInTerminal(const QString &directory);
    void updateColumnsForWidth(int width);
    QStringList selectedPaths() const;
    void copySelectionPaths();
    void renameSelection();
    void deleteSelection();
    void createFolder();
    void compressSelection();
    void extractSelection();
    void updateFooter();

    QString sevenZipEngine() const;
    bool runSevenZip(const QStringList &arguments, const QString &workingDir,
                     const QString &title);

    ToolScaffold *m_scaffold = nullptr;
    QFileSystemModel *m_model = nullptr;
    QTreeView *m_view = nullptr;
    QListWidget *m_places = nullptr;
    QLineEdit *m_address = nullptr;
    SvgButton *m_back = nullptr;
    SvgButton *m_forward = nullptr;

    QStringList m_history;
    int m_historyIndex = -1;
    QString m_currentPath;
    bool m_pickerMode = false;
};

ToolInfo makeFileExplorerTool();
