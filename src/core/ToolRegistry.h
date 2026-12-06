#pragma once

#include <QString>
#include <QStringList>
#include <QWidget>

#include <functional>
#include <vector>

struct ToolInfo {
    QString id;
    QString name;
    QString description;
    QString category;
    QString badge;
    QString icon;
    bool scrollable = true;
    bool keepAlive = false;
    std::function<QWidget *(QWidget *parent)> create;
};

class ToolRegistry {
public:
    static ToolRegistry &instance();

    void add(ToolInfo info);

    const std::vector<ToolInfo> &tools() const { return m_tools; }
    const ToolInfo *find(const QString &id) const;
    QStringList categories() const;

private:
    ToolRegistry();

    std::vector<ToolInfo> m_tools;
};
