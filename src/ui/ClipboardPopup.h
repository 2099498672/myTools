#pragma once

#include <QWidget>

class QListWidget;

class ClipboardPopup : public QWidget {
    Q_OBJECT
public:
    explicit ClipboardPopup(QWidget *parent = nullptr);

    void showNearCursor();

protected:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void reload();
    void copyCurrent();

    QListWidget *m_list = nullptr;
};
