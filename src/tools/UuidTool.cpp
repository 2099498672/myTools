#include "tools/UuidTool.h"

#include "core/ToolRegistry.h"
#include "tools/ToolUtils.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QHBoxLayout>
#include <QLabel>
#include <QSpinBox>
#include <QUuid>
#include <QVBoxLayout>

UuidTool::UuidTool(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto *bar = new QHBoxLayout;
    bar->setSpacing(8);

    bar->addWidget(new QLabel(QStringLiteral("数量"), this));
    m_count = new QSpinBox(this);
    m_count->setRange(1, 200);
    m_count->setValue(5);
    m_count->setFixedWidth(80);
    bar->addWidget(m_count);

    m_upper = new QCheckBox(QStringLiteral("大写"), this);
    m_noDash = new QCheckBox(QStringLiteral("无连字符"), this);
    bar->addWidget(m_upper);
    bar->addWidget(m_noDash);
    bar->addStretch(1);

    auto *generateButton = makeButton(QStringLiteral("生成"), this, QStringLiteral("Primary"));
    auto *copyButton = makeButton(QStringLiteral("复制"));
    bar->addWidget(generateButton);
    bar->addWidget(copyButton);
    layout->addLayout(bar);

    m_output = makeEditor(this, QStringLiteral("生成的 UUID"));
    m_output->setReadOnly(true);
    layout->addWidget(m_output, 1);

    connect(generateButton, &QPushButton::clicked, this, &UuidTool::generate);
    connect(m_count, &QSpinBox::valueChanged, this, &UuidTool::generate);
    connect(m_upper, &QCheckBox::toggled, this, &UuidTool::generate);
    connect(m_noDash, &QCheckBox::toggled, this, &UuidTool::generate);
    connect(copyButton, &QPushButton::clicked, this, [this] {
        const QString text = m_output->toPlainText();
        if (!text.isEmpty())
            QApplication::clipboard()->setText(text);
    });

    generate();
}

void UuidTool::generate()
{
    QStringList lines;
    lines.reserve(m_count->value());

    for (int i = 0; i < m_count->value(); ++i) {
        QString value = QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (m_noDash->isChecked())
            value.remove(QLatin1Char('-'));
        if (m_upper->isChecked())
            value = value.toUpper();
        lines.append(value);
    }

    m_output->setPlainText(lines.join(QLatin1Char('\n')));
}

ToolInfo makeUuidTool()
{
    ToolInfo info;
    info.id = QStringLiteral("uuid");
    info.name = QStringLiteral("UUID 生成");
    info.description = QStringLiteral("批量生成 UUID v4，可去连字符");
    info.category = QStringLiteral("开发");
    info.badge = QStringLiteral("ID");
    info.icon = QStringLiteral("hash");
    info.create = [](QWidget *parent) -> QWidget * { return new UuidTool(parent); };
    return info;
}
