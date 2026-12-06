#include "ui/FilePickerDialog.h"

#include "tools/FileExplorerTool.h"

#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QShowEvent>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <dwmapi.h>
#endif

FilePickerDialog::FilePickerDialog(const QString &title, const QStringList &nameFilters,
                                   const QString &initialDir, QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("FilePickerDialog"));
    setWindowTitle(title);
    setModal(true);
    setMinimumSize(900, 600);
    resize(1040, 720);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_explorer = new FileExplorerTool(this, true, nameFilters);
    layout->addWidget(m_explorer, 1);

    auto *footer = new QWidget(this);
    footer->setObjectName(QStringLiteral("FilePickerFooter"));
    footer->setAttribute(Qt::WA_StyledBackground, true);
    auto *footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(16, 10, 16, 10);
    footerLayout->setSpacing(8);

    m_selectionLabel = new QLabel(QStringLiteral("请选择文件"), footer);
    m_selectionLabel->setObjectName(QStringLiteral("SettingsNote"));
    m_selectionLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    footerLayout->addWidget(m_selectionLabel, 1);

    auto *cancel = new QPushButton(QStringLiteral("取消"), footer);
    cancel->setFixedHeight(30);
    m_openButton = new QPushButton(QStringLiteral("打开"), footer);
    m_openButton->setObjectName(QStringLiteral("Primary"));
    m_openButton->setFixedHeight(30);
    m_openButton->setEnabled(false);
    footerLayout->addWidget(cancel);
    footerLayout->addWidget(m_openButton);

    layout->addWidget(footer);

    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_openButton, &QPushButton::clicked, this, [this] {
        if (!m_selectedPath.isEmpty())
            accept();
    });
    connect(m_explorer, &FileExplorerTool::selectionChanged, this,
            &FilePickerDialog::updateSelection);
    connect(m_explorer, &FileExplorerTool::fileActivated, this,
            [this](const QString &path) {
                if (!QFileInfo(path).isFile())
                    return;
                m_selectedPath = path;
                accept();
            });

    if (!initialDir.isEmpty())
        m_explorer->setInitialDirectory(initialDir);
    updateSelection();
}

void FilePickerDialog::updateSelection()
{
    m_selectedPath = m_explorer->selectedPath();
    const bool valid = !m_selectedPath.isEmpty()
        && QFileInfo(m_selectedPath).isFile();
    m_openButton->setEnabled(valid);
    m_selectionLabel->setText(
        valid ? QFileInfo(m_selectedPath).fileName() : QStringLiteral("请选择文件"));
}

QString FilePickerDialog::pickFile(QWidget *parent, const QString &title,
                                   const QStringList &nameFilters,
                                   const QString &initialDir)
{
    FilePickerDialog dialog(title, nameFilters, initialDir, parent);
    if (dialog.exec() == QDialog::Accepted)
        return dialog.selectedPath();
    return QString();
}

void FilePickerDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);

#ifdef Q_OS_WIN
    HWND hwnd = reinterpret_cast<HWND>(winId());
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark,
                          sizeof(dark));
    const int corner = 2;
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner,
                          sizeof(corner));
#endif
}
