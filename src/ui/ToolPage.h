#pragma once

#include <QString>
#include <QWidget>

#include <functional>

struct ToolInfo;
class QScrollArea;

class ToolPage : public QWidget {
    Q_OBJECT
public:
    ToolPage(QString toolId, QString title, QString iconName, QWidget *content,
             bool scrollable = false, bool keepAlive = false,
             QWidget *parent = nullptr);
    ToolPage(const ToolInfo &info, QWidget *content, QWidget *parent = nullptr);

    const QString &toolId() const { return m_toolId; }
    const QString &title() const { return m_title; }
    const QString &iconName() const { return m_iconName; }
    QWidget *content() const { return m_content; }
    bool keepAlive() const { return m_keepAlive; }

    void setTitle(const QString &title);
    void setIconName(const QString &iconName);

    void setFocusHandler(std::function<void()> handler);
    void setCloseGuard(std::function<bool()> guard);
    void setCloseHandler(std::function<void()> handler);

    virtual void focusDefault();
    virtual bool canClose() const;
    virtual void aboutToClose();

    QWidget *takeContent();

    static ToolPage *of(QWidget *content);

signals:
    void titleChanged(const QString &title);
    void iconChanged(const QString &iconName);

private:
    QString m_toolId;
    QString m_title;
    QString m_iconName;
    QWidget *m_content = nullptr;
    QScrollArea *m_scroll = nullptr;
    bool m_keepAlive = false;
    std::function<void()> m_focusHandler;
    std::function<bool()> m_closeGuard;
    std::function<void()> m_closeHandler;
};
