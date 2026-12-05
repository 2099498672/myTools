#pragma once

#include <QWidget>

class QHBoxLayout;
class QVBoxLayout;
class QLabel;

class ToolScaffold : public QWidget {
    Q_OBJECT
public:
    explicit ToolScaffold(QWidget *parent = nullptr);

    QHBoxLayout *toolbar() const { return m_toolbarLayout; }
    QVBoxLayout *content() const { return m_contentLayout; }
    QLabel *footer() const { return m_footer; }
    void setFooterText(const QString &text);
    void setToolbarVisible(bool visible);

private:
    QWidget *m_toolbar = nullptr;
    QWidget *m_content = nullptr;
    QHBoxLayout *m_toolbarLayout = nullptr;
    QVBoxLayout *m_contentLayout = nullptr;
    QLabel *m_footer = nullptr;
};
