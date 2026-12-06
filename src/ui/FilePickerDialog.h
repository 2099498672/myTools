#pragma once

#include <QDialog>
#include <QStringList>

class FileExplorerTool;
class QLabel;
class QPushButton;
class QShowEvent;

class FilePickerDialog : public QDialog {
    Q_OBJECT
public:
    FilePickerDialog(const QString &title, const QStringList &nameFilters,
                     const QString &initialDir, QWidget *parent = nullptr);

    QString selectedPath() const { return m_selectedPath; }

    static QString pickFile(QWidget *parent, const QString &title,
                            const QStringList &nameFilters,
                            const QString &initialDir = QString());

protected:
    void showEvent(QShowEvent *event) override;

private:
    void updateSelection();

    FileExplorerTool *m_explorer = nullptr;
    QLabel *m_selectionLabel = nullptr;
    QPushButton *m_openButton = nullptr;
    QString m_selectedPath;
};
