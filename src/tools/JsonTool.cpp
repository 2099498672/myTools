#include "tools/JsonTool.h"

#include "core/ToolRegistry.h"
#include "tools/ToolUtils.h"

#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLabel>
#include <QSplitter>
#include <QVBoxLayout>

JsonTool::JsonTool(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto *bar = new QHBoxLayout;
    bar->setSpacing(8);
    auto *prettyButton = makeButton(QStringLiteral("格式化"), this, QStringLiteral("Primary"));
    auto *compactButton = makeButton(QStringLiteral("压缩"));
    auto *copyButton = makeButton(QStringLiteral("复制结果"));
    auto *clearButton = makeButton(QStringLiteral("清空"));
    bar->addWidget(prettyButton);
    bar->addWidget(compactButton);
    bar->addStretch(1);
    bar->addWidget(copyButton);
    bar->addWidget(clearButton);
    layout->addLayout(bar);

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setChildrenCollapsible(false);
    m_input = makeEditor(splitter, QStringLiteral("在此粘贴 JSON…"));
    m_output = makeEditor(splitter, QStringLiteral("格式化结果"));
    m_output->setReadOnly(true);
    splitter->addWidget(m_input);
    splitter->addWidget(m_output);
    splitter->setSizes({600, 600});
    layout->addWidget(splitter, 1);

    m_status = new QLabel(QStringLiteral("等待输入"), this);
    m_status->setObjectName(QStringLiteral("Hint"));
    layout->addWidget(m_status);

    connect(prettyButton, &QPushButton::clicked, this, [this] { apply(true); });
    connect(compactButton, &QPushButton::clicked, this, [this] { apply(false); });
    connect(clearButton, &QPushButton::clicked, this, [this] {
        m_input->clear();
        m_output->clear();
        setStatus(m_status, true, QStringLiteral("已清空"));
    });
    connect(copyButton, &QPushButton::clicked, this, [this] {
        const QString text = m_output->toPlainText();
        if (text.isEmpty()) {
            setStatus(m_status, false, QStringLiteral("没有可复制的内容"));
            return;
        }
        QApplication::clipboard()->setText(text);
        setStatus(m_status, true, QStringLiteral("已复制到剪贴板"));
    });
}

void JsonTool::apply(bool pretty)
{
    const QByteArray data = m_input->toPlainText().toUtf8();
    if (data.trimmed().isEmpty()) {
        setStatus(m_status, false, QStringLiteral("输入为空"));
        return;
    }

    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError) {
        setStatus(m_status, false,
                  QStringLiteral("解析失败：%1（偏移 %2）")
                      .arg(error.errorString())
                      .arg(error.offset));
        return;
    }

    m_output->setPlainText(QString::fromUtf8(
        document.toJson(pretty ? QJsonDocument::Indented : QJsonDocument::Compact)));
    setStatus(m_status, true, pretty ? QStringLiteral("格式化成功") : QStringLiteral("压缩成功"));
}

ToolInfo makeJsonTool()
{
    ToolInfo info;
    info.id = QStringLiteral("json");
    info.name = QStringLiteral("JSON 格式化");
    info.description = QStringLiteral("格式化、压缩与校验 JSON");
    info.category = QStringLiteral("文本");
    info.badge = QStringLiteral("{}");
    info.icon = QStringLiteral("braces");
    info.create = [](QWidget *parent) -> QWidget * { return new JsonTool(parent); };
    return info;
}
