#include "tools/TimestampTool.h"

#include "core/ToolRegistry.h"
#include "tools/ToolUtils.h"

#include <QDateTime>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QTimer>
#include <QVBoxLayout>

namespace {
QLineEdit *makeOutput(QWidget *parent)
{
    auto *edit = new QLineEdit(parent);
    edit->setReadOnly(true);
    edit->setObjectName(QStringLiteral("Output"));
    return edit;
}
} // namespace

TimestampTool::TimestampTool(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    layout->addWidget(makeSectionLabel(QStringLiteral("当前时间"), this));
    m_now = new QLabel(this);
    m_now->setObjectName(QStringLiteral("NowValue"));
    m_now->setWordWrap(false);
    m_now->setMinimumHeight(72);
    m_now->setTextFormat(Qt::PlainText);
    layout->addWidget(m_now);

    layout->addSpacing(4);
    layout->addWidget(makeSectionLabel(QStringLiteral("时间戳 → 日期"), this));

    auto *timestampRow = new QHBoxLayout;
    timestampRow->setSpacing(8);
    m_tsInput = new QLineEdit(this);
    m_tsInput->setPlaceholderText(QStringLiteral("例如 1701690000 或 1701690000000"));
    auto *timestampButton = makeButton(QStringLiteral("转换"), this, QStringLiteral("Primary"));
    timestampRow->addWidget(m_tsInput, 1);
    timestampRow->addWidget(timestampButton);
    layout->addLayout(timestampRow);

    m_localOut = makeOutput(this);
    m_utcOut = makeOutput(this);
    m_isoOut = makeOutput(this);

    auto *timestampGrid = new QGridLayout;
    timestampGrid->setHorizontalSpacing(10);
    timestampGrid->setVerticalSpacing(6);
    auto addFormRow = [this, timestampGrid](int row, const QString &text, QLineEdit *field) {
        auto *label = new QLabel(text, this);
        label->setObjectName(QStringLiteral("FormLabel"));
        label->setMinimumWidth(44);
        timestampGrid->addWidget(label, row, 0, Qt::AlignLeft | Qt::AlignVCenter);
        timestampGrid->addWidget(field, row, 1);
    };
    addFormRow(0, QStringLiteral("本地"), m_localOut);
    addFormRow(1, QStringLiteral("UTC"), m_utcOut);
    addFormRow(2, QStringLiteral("ISO"), m_isoOut);
    timestampGrid->setColumnStretch(1, 1);
    layout->addLayout(timestampGrid);

    layout->addSpacing(4);
    layout->addWidget(makeSectionLabel(QStringLiteral("日期 → 时间戳"), this));

    auto *dateRow = new QHBoxLayout;
    dateRow->setSpacing(8);
    m_dateInput = new QLineEdit(this);
    m_dateInput->setPlaceholderText(QStringLiteral("2026-12-04 21:42:08"));
    m_dateInput->setText(
        QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
    auto *dateButton = makeButton(QStringLiteral("转换"), this, QStringLiteral("Primary"));
    dateRow->addWidget(m_dateInput, 1);
    dateRow->addWidget(dateButton);
    layout->addLayout(dateRow);

    m_secOut = makeOutput(this);
    m_msOut = makeOutput(this);

    auto *dateGrid = new QGridLayout;
    dateGrid->setHorizontalSpacing(10);
    dateGrid->setVerticalSpacing(6);
    auto addDateRow = [this, dateGrid](int row, const QString &text, QLineEdit *field) {
        auto *label = new QLabel(text, this);
        label->setObjectName(QStringLiteral("FormLabel"));
        label->setMinimumWidth(44);
        dateGrid->addWidget(label, row, 0, Qt::AlignLeft | Qt::AlignVCenter);
        dateGrid->addWidget(field, row, 1);
    };
    addDateRow(0, QStringLiteral("秒"), m_secOut);
    addDateRow(1, QStringLiteral("毫秒"), m_msOut);
    dateGrid->setColumnStretch(1, 1);
    layout->addLayout(dateGrid);

    layout->addStretch(1);

    connect(timestampButton, &QPushButton::clicked, this, &TimestampTool::timestampToDate);
    connect(m_tsInput, &QLineEdit::returnPressed, this, &TimestampTool::timestampToDate);
    connect(dateButton, &QPushButton::clicked, this, &TimestampTool::dateToTimestamp);
    connect(m_dateInput, &QLineEdit::returnPressed, this, &TimestampTool::dateToTimestamp);

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &TimestampTool::updateNow);
    timer->start(1000);

    updateNow();
}

void TimestampTool::updateNow()
{
    const QDateTime now = QDateTime::currentDateTime();
    m_now->setText(QStringLiteral("%1\n%2 秒\n%3 毫秒")
                       .arg(now.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")))
                       .arg(QString::number(now.toSecsSinceEpoch()))
                       .arg(QString::number(now.toMSecsSinceEpoch())));
}

void TimestampTool::timestampToDate()
{
    const QString text = m_tsInput->text().trimmed();
    if (text.isEmpty())
        return;

    bool ok = false;
    const qint64 value = text.toLongLong(&ok);
    if (!ok) {
        m_localOut->setText(QStringLiteral("无效的时间戳"));
        m_utcOut->clear();
        m_isoOut->clear();
        return;
    }

    const qint64 millis = value > 99999999999LL ? value : value * 1000;
    const QDateTime dateTime = QDateTime::fromMSecsSinceEpoch(millis);
    m_localOut->setText(dateTime.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
    m_utcOut->setText(dateTime.toUTC().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss 'UTC'")));
    m_isoOut->setText(dateTime.toUTC().toString(Qt::ISODateWithMs));
}

void TimestampTool::dateToTimestamp()
{
    const QString text = m_dateInput->text().trimmed();
    if (text.isEmpty())
        return;

    QDateTime dateTime = QDateTime::fromString(text, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    if (!dateTime.isValid())
        dateTime = QDateTime::fromString(text, Qt::ISODate);
    if (!dateTime.isValid()) {
        m_secOut->setText(QStringLiteral("无效的日期"));
        m_msOut->clear();
        return;
    }

    m_secOut->setText(QString::number(dateTime.toSecsSinceEpoch()));
    m_msOut->setText(QString::number(dateTime.toMSecsSinceEpoch()));
}

void TimestampTool::copyText(const QString &text)
{
    Q_UNUSED(text);
}

ToolInfo makeTimestampTool()
{
    ToolInfo info;
    info.id = QStringLiteral("timestamp");
    info.name = QStringLiteral("时间戳转换");
    info.description = QStringLiteral("Unix 时间戳与本地 / UTC 互转");
    info.category = QStringLiteral("时间");
    info.badge = QStringLiteral("TS");
    info.icon = QStringLiteral("clock");
    info.create = [](QWidget *parent) -> QWidget * { return new TimestampTool(parent); };
    return info;
}
