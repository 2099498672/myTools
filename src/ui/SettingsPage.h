#pragma once

#include "core/SessionRecorder.h"

#include <QKeySequence>
#include <QWidget>

#include <functional>

class QLabel;
class QKeySequenceEdit;
class QListWidget;
class QPushButton;
class QShowEvent;
class QSpinBox;
class RoundedComboBox;

class SettingsPage : public QWidget {
    Q_OBJECT
public:
    explicit SettingsPage(QWidget *parent = nullptr);

    void setShortcutApplier(
        std::function<bool(const QKeySequence &, const QKeySequence &)> applier);
    void setTerminalShortcutApplier(
        std::function<bool(const QKeySequence &)> applier);

signals:
    void closeActionChanged(bool toTray);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void applyShortcuts();
    void resetShortcuts();
    void updateRecordingPaths();
    void refreshRecordings();
    void updateRecordButtons();
    void chooseRecordingDirectory(SessionRecorder::Kind kind);
    QString selectedRecordingPath() const;
    void openSelectedRecording();
    void copySelectedRecording();
    void deleteSelectedRecording();

    RoundedComboBox *m_closeAction = nullptr;
    QLabel *m_autoStartError = nullptr;
    QKeySequenceEdit *m_showShortcut = nullptr;
    QKeySequenceEdit *m_clipboardShortcut = nullptr;
    QKeySequenceEdit *m_terminalShortcut = nullptr;
    QLabel *m_shortcutError = nullptr;
    QListWidget *m_recordList = nullptr;
    QLabel *m_recordDirs[3] = {};
    QSpinBox *m_pdfHistoryLimit = nullptr;
    QPushButton *m_openRecord = nullptr;
    QPushButton *m_copyRecord = nullptr;
    QPushButton *m_deleteRecord = nullptr;
    QKeySequence m_savedShow;
    QKeySequence m_savedClipboard;
    QKeySequence m_savedTerminal;
    std::function<bool(const QKeySequence &, const QKeySequence &)> m_shortcutApplier;
    std::function<bool(const QKeySequence &)> m_terminalShortcutApplier;
};
