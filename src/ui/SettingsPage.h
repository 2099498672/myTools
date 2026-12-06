#pragma once

#include <QKeySequence>
#include <QWidget>

#include <functional>

class QLabel;
class QKeySequenceEdit;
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

private:
    void applyShortcuts();
    void resetShortcuts();

    RoundedComboBox *m_closeAction = nullptr;
    QLabel *m_autoStartError = nullptr;
    QKeySequenceEdit *m_showShortcut = nullptr;
    QKeySequenceEdit *m_clipboardShortcut = nullptr;
    QKeySequenceEdit *m_terminalShortcut = nullptr;
    QLabel *m_shortcutError = nullptr;
    QKeySequence m_savedShow;
    QKeySequence m_savedClipboard;
    QKeySequence m_savedTerminal;
    std::function<bool(const QKeySequence &, const QKeySequence &)> m_shortcutApplier;
    std::function<bool(const QKeySequence &)> m_terminalShortcutApplier;
};
