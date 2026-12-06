#include <QApplication>
#include <QColor>
#include <QFile>
#include <QFont>
#include <QIcon>
#include <QPalette>
#include <QPixmap>
#include <QStringList>
#include <QTimer>

#include "ui/MainWindow.h"
#include "core/AnimProbe.h"
#include "core/AutoStart.h"
#include "core/ClipboardStore.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("MyTool"));
    QApplication::setApplicationDisplayName(QStringLiteral("mTools"));
    QApplication::setOrganizationName(QStringLiteral("MyTool"));
    QApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    AutoStart::refresh();

    app.setStyle(QStringLiteral("Fusion"));
    QFont font;
    font.setFamilies(QStringList{QStringLiteral("Segoe UI Variable Text"),
                                 QStringLiteral("Microsoft YaHei UI")});
    font.setPixelSize(13);
    app.setFont(font);

    QPalette palette;
    palette.setColor(QPalette::Window, QColor(QStringLiteral("#10151c")));
    palette.setColor(QPalette::WindowText, QColor(QStringLiteral("#E8EEF6")));
    palette.setColor(QPalette::Base, QColor(QStringLiteral("#141a22")));
    palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#18202a")));
    palette.setColor(QPalette::Text, QColor(QStringLiteral("#E8EEF6")));
    palette.setColor(QPalette::Button, QColor(QStringLiteral("#1c232d")));
    palette.setColor(QPalette::ButtonText, QColor(QStringLiteral("#D8E0EA")));
    palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#8AB4F8")));
    palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#0B1320")));
    palette.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#2A2A2A")));
    palette.setColor(QPalette::ToolTipText, QColor(QStringLiteral("#E6E6E6")));
    app.setPalette(palette);

    app.setWindowIcon(QIcon(QStringLiteral(":/icon.png")));

    QFile qss(QStringLiteral(":/style.qss"));
    if (qss.open(QIODevice::ReadOnly))
        app.setStyleSheet(QString::fromUtf8(qss.readAll()));

    ClipboardStore::instance().start();
    if (qEnvironmentVariableIsSet("MYTOOL_ANIM_TRACE"))
        AnimProbe::install();

    MainWindow window;
    window.show();

    const QStringList arguments = QCoreApplication::arguments();
    const int openIndex = arguments.indexOf(QStringLiteral("--open"));
    if (openIndex >= 0 && openIndex + 1 < arguments.size()) {
        QMetaObject::invokeMethod(&window, "openTool",
                                  Q_ARG(QString, arguments.at(openIndex + 1)));
    }

    const int pdfIndex = arguments.indexOf(QStringLiteral("--pdf"));
    if (pdfIndex >= 0 && pdfIndex + 1 < arguments.size()) {
        QMetaObject::invokeMethod(&window, "openPdfFile",
                                  Q_ARG(QString, arguments.at(pdfIndex + 1)));
    }

    if (arguments.contains(QStringLiteral("--demo")))
        QMetaObject::invokeMethod(&window, "openDemoWorkspace");

    if (arguments.contains(QStringLiteral("--demo-close"))) {
        QTimer::singleShot(400, &window, [&window] {
            QMetaObject::invokeMethod(&window, "demoCloseActivePane");
        });
    }

    const int shotIndex = arguments.indexOf(QStringLiteral("--shot"));
    if (shotIndex >= 0 && shotIndex + 1 < arguments.size()) {
        const QString file = arguments.at(shotIndex + 1);
        int delay = 700;
        const int delayIndex = arguments.indexOf(QStringLiteral("--shot-delay"));
        if (delayIndex >= 0 && delayIndex + 1 < arguments.size())
            delay = arguments.at(delayIndex + 1).toInt();
        QTimer::singleShot(delay, &window, [&window, file] {
            window.grab().save(file);
            QCoreApplication::quit();
        });
    }
    return app.exec();
}
