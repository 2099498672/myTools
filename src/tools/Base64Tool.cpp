#include "tools/Base64Tool.h"

#include "core/ToolRegistry.h"
#include "tools/ToolUtils.h"

#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QLabel>
#include <QSplitter>
#include <QVBoxLayout>

Base64Tool::Base64Tool(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto *bar = new QHBoxLayout;
    bar->setSpacing(8);
    auto *encodeButton = makeButton(QStringLiteral("编码 →"), this, QStringLiteral("Primary"));
    auto *decodeButton = makeButton(QStringLiteral("← 解码"));
    auto *swapButton = makeButton(QStringLiteral("交换"));
    auto *copyButton = makeButton(QStringLiteral("复制结果"));
    auto *clearButton = makeButton(QStringLiteral("清空"));
    bar->addWidget(encodeButton);
    bar->addWidget(decodeButton);
    bar->addWidget(swapButton);
    bar->addStretch(1);
    bar->addWidget(copyButton);
    bar->addWidget(clearButton);
    layout->addLayout(bar);

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setChildrenCollapsible(false);
    m_input = makeEditor(splitter, QStringLiteral("输入普通文本或 Base64…"));
    m_output = makeEditor(splitter, QStringLiteral("结果"));
    m_output->setReadOnly(true);
    splitter->addWidget(m_input);
    splitter->addWidget(m_output);
    splitter->setSizes({600, 600});
    layout->addWidget(splitter, 1);

    m_status = new QLabel(QStringLiteral("UTF-8 文本与 Base64 互转"), this);
    m_status->setObjectName(QStringLiteral("Hint"));
    layout->addWidget(m_status);

    connect(encodeButton, &QPushButton::clicked, this, &Base64Tool::encode);
    connect(decodeButton, &QPushButton::clicked, this, &Base64Tool::decode);
    connect(swapButton, &QPushButton::clicked, this, &Base64Tool::swap);
    connect(clearButton, &QPushButton::clicked, this, [this] {
        m_input->clear();
        m_output->clear();
        report(true, QStringLiteral("已清空"));
    });
    connect(copyButton, &QPushButton::clicked, this, [this] {
        const QString text = m_output->toPlainText();
        if (text.isEmpty()) {
            report(false, QStringLiteral("没有可复制的内容"));
            return;
        }
        QApplication::clipboard()->setText(text);
        report(true, QStringLiteral("已复制到剪贴板"));
    });
}

void Base64Tool::encode()
{
    const QByteArray data = m_input->toPlainText().toUtf8();
    if (data.isEmpty()) {
        report(false, QStringLiteral("输入为空"));
        return;
    }
    const QByteArray encoded = data.toBase64();
    m_output->setPlainText(QString::fromLatin1(encoded));
    report(true, QStringLiteral("编码完成（%1 → %2 字节）").arg(data.size()).arg(encoded.size()));
}

void Base64Tool::decode()
{
    const QByteArray data = m_input->toPlainText().trimmed().toUtf8();
    if (data.isEmpty()) {
        report(false, QStringLiteral("输入为空"));
        return;
    }

    const auto result = QByteArray::fromBase64Encoding(data);
    if (!result) {
        report(false, QStringLiteral("无效的 Base64 内容"));
        return;
    }

    m_output->setPlainText(QString::fromUtf8(result.decoded));
    report(true, QStringLiteral("解码完成（%1 字节）").arg(result.decoded.size()));
}

void Base64Tool::swap()
{
    const QString output = m_output->toPlainText();
    m_output->setPlainText(m_input->toPlainText());
    m_input->setPlainText(output);
    report(true, QStringLiteral("已交换输入与结果"));
}

void Base64Tool::report(bool ok, const QString &message)
{
    setStatus(m_status, ok, message);
}

ToolInfo makeBase64Tool()
{
    ToolInfo info;
    info.id = QStringLiteral("base64");
    info.name = QStringLiteral("Base64 编解码");
    info.description = QStringLiteral("文本与 Base64 互转，支持 UTF-8");
    info.category = QStringLiteral("编码");
    info.badge = QStringLiteral("B64");
    info.icon = QStringLiteral("code");
    info.create = [](QWidget *parent) -> QWidget * { return new Base64Tool(parent); };
    return info;
}
