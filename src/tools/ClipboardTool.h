#pragma once

#include <QVector>
#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QShowEvent;
class QTimer;
class QVBoxLayout;
class SvgButton;
class ToolScaffold;

struct ClipboardEntry;

class ClipboardTool : public QWidget {
    Q_OBJECT
public:
    enum class Filter {
        All,
        Text,
        Image,
        Files,
    };

    explicit ClipboardTool(QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void refresh();
    void rebuildList(const QVector<const ClipboardEntry *> &entries);
    QWidget *createRow(const ClipboardEntry &entry);
    void showStatus(const QString &message);
    void clearHistory();
    void togglePause();
    void syncPauseButton();
    void selectPrevious();
    void selectNext();
    void copySelected();
    void setKeyboardIndex(int index);
    void updateRowSelection();

    ToolScaffold *m_scaffold = nullptr;
    QLineEdit *m_search = nullptr;
    QComboBox *m_filter = nullptr;
    QPushButton *m_pause = nullptr;
    SvgButton *m_clear = nullptr;
    QLabel *m_feedback = nullptr;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_list = nullptr;
    QVBoxLayout *m_listLayout = nullptr;
    QTimer *m_statusTimer = nullptr;
    QVector<QWidget *> m_rowWidgets;
    QVector<QString> m_visibleIds;
    QString m_renderedSignature;
    int m_keyboardIndex = -1;
    bool m_listBuilt = false;
};

struct ToolInfo;
ToolInfo makeClipboardTool();
