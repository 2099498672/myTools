#pragma once

#include <QColor>
#include <QFont>
#include <QFontDatabase>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>

inline QFont monoFont(int pixelSize = 14)
{
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPixelSize(pixelSize);
    return font;
}

inline QPlainTextEdit *makeEditor(QWidget *parent, const QString &placeholder = QString())
{
    auto *editor = new QPlainTextEdit(parent);
    editor->setFont(monoFont());
    editor->setPlaceholderText(placeholder);
    editor->setLineWrapMode(QPlainTextEdit::NoWrap);
    return editor;
}

inline QPushButton *makeButton(const QString &text, QWidget *parent = nullptr,
                               const QString &objectName = QString())
{
    auto *button = new QPushButton(text, parent);
    if (!objectName.isEmpty())
        button->setObjectName(objectName);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

inline QLabel *makeSectionLabel(const QString &text, QWidget *parent = nullptr)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("Section"));
    return label;
}

inline void setStatus(QLabel *label, bool ok, const QString &text)
{
    label->setText(text);
    label->setStyleSheet(ok ? QStringLiteral("color:#7BD3AC;") : QStringLiteral("color:#E08A8A;"));
}
