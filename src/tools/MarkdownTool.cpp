#include "tools/MarkdownTool.h"

#include "core/ToolRegistry.h"
#include "ui/FilePickerDialog.h"
#include "ui/IconFactory.h"
#include "ui/SvgButton.h"
#include "ui/ToolPage.h"
#include "ui/ToolScaffold.h"
#include "ui/UiKit.h"
#include "ui/WorkspaceView.h"
#include "ui/WebView2Host.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QSaveFile>
#include <QScrollBar>
#include <QSettings>
#include <QShortcut>
#include <QSplitter>
#include <QStandardPaths>
#include <QStringList>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextEdit>
#include <QTextDocument>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace {

// The preview is a native WebView2 child HWND, so a regular Qt child widget
// cannot cover it while the controller is resizing. This top-level curtain
// hides the old view and the resize entirely, then reveals the new layout.
class MarkdownSwitchCover : public QWidget {
public:
    explicit MarkdownSwitchCover(QWidget *owner)
        : QWidget(owner, Qt::Tool | Qt::FramelessWindowHint
                               | Qt::WindowStaysOnTopHint
                               | Qt::WindowTransparentForInput
                               | Qt::NoDropShadowWindowHint)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_ShowWithoutActivating);
        m_hold.setSingleShot(true);
        connect(&m_hold, &QTimer::timeout, this, [this] { hide(); });
    }

    void showBlank(const QRect &rect)
    {
        m_hold.stop();
        setGeometry(rect);
        show();
        raise();
        update();
    }

    void holdFor(int holdMs) { m_hold.start(holdMs); }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.fillRect(rect(), QColor(QStringLiteral("#10151c")));
    }

private:
    QTimer m_hold;
};

class MarkdownHighlighter : public QSyntaxHighlighter {
public:
    explicit MarkdownHighlighter(QTextDocument *document)
        : QSyntaxHighlighter(document)
    {
        m_heading = makeFormat("#8ab4f8", true);
        m_quote = makeFormat("#8fae9b");
        m_list = makeFormat("#8ab4f8", true);
        m_code = makeFormat("#e7c787");
        m_code.setBackground(QColor(QStringLiteral("#171c1f")));
        m_math = makeFormat("#c9a7ff");
        m_bold = makeFormat("#f1f6f3", true);
        m_italic = makeFormat("#d6deda");
        m_italic.setFontItalic(true);
        m_strike = makeFormat("#8f9b96");
        m_strike.setFontStrikeOut(true);
        m_mark = makeFormat("#f6e7b8");
        m_mark.setBackground(QColor(QStringLiteral("#5a4a1f")));
        m_link = makeFormat("#7fc8ff");
        m_link.setFontUnderline(true);
        m_footnote = makeFormat("#b48cf2");
        m_html = makeFormat("#9aa7b0");
        m_table = makeFormat("#9fb0c8");
        m_hr = makeFormat("#5f6b73");
        m_frontMatter = makeFormat("#7b858c");
        m_done = makeFormat("#62c98e", true);
        m_todo = makeFormat("#8fae9b");

        m_headingPattern = QRegularExpression(
            QStringLiteral(R"(^\s{0,3}#{1,6}\s+.*$)"));
        m_quotePattern = QRegularExpression(
            QStringLiteral(R"(^\s{0,3}>\s?.*$)"));
        m_tablePattern = QRegularExpression(
            QStringLiteral(R"(^\s*\|.*\|\s*$)"));
        m_hrPattern = QRegularExpression(
            QStringLiteral(R"(^\s*(?:-{3,}|\*{3,}|_{3,})\s*$)"));
        m_taskPattern = QRegularExpression(
            QStringLiteral(R"(^\s*[-*+]\s+\[[ xX]\](?:\s+)?)"));
        m_listPattern = QRegularExpression(
            QStringLiteral(R"(^\s*(?:[-*+]|\d+\.)\s+)"));

        m_rules.append({QRegularExpression(
                            QStringLiteral(R"(\*\*[^*\n]+\*\*|__[^_\n]+__)")),
                        m_bold});
        m_rules.append({QRegularExpression(
                            QStringLiteral(R"((?<!\*)\*[^*\n]+\*(?!\*)|(?<!_)_[^_\n]+_(?!_))")),
                        m_italic});
        m_rules.append({QRegularExpression(
                            QStringLiteral(R"(~~[^~\n]+~~)")),
                        m_strike});
        m_rules.append({QRegularExpression(
                            QStringLiteral(R"(==[^=\n]+==)")),
                        m_mark});
        m_rules.append({QRegularExpression(
                            QStringLiteral(R"(!?\[[^\]]*\]\([^)]+\))")),
                        m_link});
        m_rules.append({QRegularExpression(
                            QStringLiteral(R"(\[\^[^\]]+\])")),
                        m_footnote});
        m_rules.append({QRegularExpression(
                            QStringLiteral(R"(\$\$[^$\n]+\$\$|\$(?!\$)[^$\n]+\$)")),
                        m_math});
        m_rules.append({QRegularExpression(
                            QStringLiteral(R"(</?[A-Za-z][^>\n]*>)")),
                        m_html});
        m_rules.append({QRegularExpression(
                            QStringLiteral(R"(https?://[^\s)]+)")),
                        m_link});
        // Apply inline code last so `$...$`, `**...**` etc. inside code spans
        // keep the code style.
        m_rules.append({QRegularExpression(
                            QStringLiteral(R"(`[^`\n]+`)")),
                        m_code});
    }

protected:
    void highlightBlock(const QString &text) override
    {
        const QString trimmed = text.trimmed();
        const int previous = previousBlockState();

        if (previous == StateFrontMatter) {
            setFormat(0, text.length(), m_frontMatter);
            setCurrentBlockState(trimmed == QStringLiteral("---")
                                         || trimmed == QStringLiteral("...")
                                     ? Normal
                                     : StateFrontMatter);
            return;
        }

        if (previous == StateCode) {
            setFormat(0, text.length(), m_code);
            setCurrentBlockState(trimmed.startsWith(QStringLiteral("```"))
                                         || trimmed.startsWith(QStringLiteral("~~~"))
                                     ? Normal
                                     : StateCode);
            return;
        }

        if (previous == StateMath) {
            setFormat(0, text.length(), m_math);
            setCurrentBlockState(trimmed.endsWith(QStringLiteral("$$")) ? Normal
                                                                        : StateMath);
            return;
        }

        if (currentBlock().blockNumber() == 0
            && trimmed == QStringLiteral("---")) {
            setFormat(0, text.length(), m_frontMatter);
            setCurrentBlockState(StateFrontMatter);
            return;
        }

        if (trimmed.startsWith(QStringLiteral("```"))
            || trimmed.startsWith(QStringLiteral("~~~"))) {
            setFormat(0, text.length(), m_code);
            setCurrentBlockState(StateCode);
            return;
        }

        if (trimmed.startsWith(QStringLiteral("$$"))) {
            setFormat(0, text.length(), m_math);
            const int close = trimmed.indexOf(QStringLiteral("$$"), 2);
            const bool singleLine = close >= 0
                && trimmed.mid(close + 2).trimmed().isEmpty();
            setCurrentBlockState(singleLine ? Normal : StateMath);
            return;
        }

        QRegularExpressionMatch match = m_headingPattern.match(text);
        if (match.hasMatch())
            setFormat(0, text.length(), m_heading);

        match = m_quotePattern.match(text);
        if (match.hasMatch())
            setFormat(0, text.length(), m_quote);

        match = m_tablePattern.match(text);
        if (match.hasMatch())
            setFormat(0, text.length(), m_table);

        match = m_hrPattern.match(text);
        if (match.hasMatch())
            setFormat(0, text.length(), m_hr);

        match = m_taskPattern.match(text);
        if (match.hasMatch()) {
            const bool done = match.captured(0).contains(QLatin1Char('x'),
                                                        Qt::CaseInsensitive);
            setFormat(match.capturedStart(), match.capturedLength(),
                      done ? m_done : m_todo);
        }

        match = m_listPattern.match(text);
        if (match.hasMatch())
            setFormat(match.capturedStart(), match.capturedLength(), m_list);

        for (const Rule &rule : m_rules) {
            QRegularExpressionMatchIterator it = rule.pattern.globalMatch(text);
            while (it.hasNext()) {
                const QRegularExpressionMatch inlineMatch = it.next();
                setFormat(inlineMatch.capturedStart(), inlineMatch.capturedLength(),
                          rule.format);
            }
        }

        setCurrentBlockState(Normal);
    }

private:
    enum State {
        Normal = 0,
        StateCode = 1,
        StateMath = 2,
        StateFrontMatter = 3
    };

    struct Rule {
        QRegularExpression pattern;
        QTextCharFormat format;
    };

    static QTextCharFormat makeFormat(const char *color, bool bold = false)
    {
        QTextCharFormat format;
        format.setForeground(QColor(QString::fromLatin1(color)));
        if (bold)
            format.setFontWeight(QFont::Bold);
        return format;
    }

    QList<Rule> m_rules;
    QTextCharFormat m_heading;
    QTextCharFormat m_quote;
    QTextCharFormat m_list;
    QTextCharFormat m_code;
    QTextCharFormat m_math;
    QTextCharFormat m_bold;
    QTextCharFormat m_italic;
    QTextCharFormat m_strike;
    QTextCharFormat m_mark;
    QTextCharFormat m_link;
    QTextCharFormat m_footnote;
    QTextCharFormat m_html;
    QTextCharFormat m_table;
    QTextCharFormat m_hr;
    QTextCharFormat m_frontMatter;
    QTextCharFormat m_done;
    QTextCharFormat m_todo;

    QRegularExpression m_headingPattern;
    QRegularExpression m_quotePattern;
    QRegularExpression m_tablePattern;
    QRegularExpression m_hrPattern;
    QRegularExpression m_taskPattern;
    QRegularExpression m_listPattern;
};

constexpr int kPreviewAssetsVersion = 1;
bool g_recoveryChecked = false;
bool g_initialMarkdownOpened = false;

QString previewAssetsDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/markdown-preview");
}

bool writeResourceFile(const QString &resourcePath, const QString &targetPath)
{
    QFile source(resourcePath);
    if (!source.open(QIODevice::ReadOnly))
        return false;

    QSaveFile target(targetPath);
    if (!target.open(QIODevice::WriteOnly))
        return false;

    const QByteArray data = source.readAll();
    if (target.write(data) != data.size())
        return false;
    return target.commit();
}

QString readBundledText(const QString &name)
{
    QFile file(QStringLiteral(":/markdown/") + name);
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(file.readAll());
}

QString markdownFromMime(const QMimeData *mime)
{
    if (!mime || !mime->hasUrls())
        return QString();
    for (const QUrl &url : mime->urls()) {
        if (!url.isLocalFile())
            continue;
        const QString path = url.toLocalFile();
        const QString suffix = QFileInfo(path).suffix().toLower();
        if (suffix == QStringLiteral("md") || suffix == QStringLiteral("markdown")
            || suffix == QStringLiteral("mdown") || suffix == QStringLiteral("mkd")) {
            return path;
        }
    }
    return QString();
}

} // namespace

MarkdownTool::MarkdownTool(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("MarkdownTool"));
    setAttribute(Qt::WA_StyledBackground, true);
    setAcceptDrops(true);

    QSettings settings;
    m_syncScroll = settings.value(QStringLiteral("markdown/syncScroll"), true).toBool();
    m_autoSave = settings.value(QStringLiteral("markdown/autoSave"), false).toBool();
    m_lightPreview = settings.value(QStringLiteral("markdown/lightPreview"), false).toBool();
    m_previewFontSize = settings.value(QStringLiteral("markdown/previewFontSize"), 14).toInt();
    m_previewWidth = settings.value(QStringLiteral("markdown/previewWidth"), 940).toInt();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_scaffold = new ToolScaffold(this);
    layout->addWidget(m_scaffold);

    auto *bar = m_scaffold->toolbar();
    bar->setContentsMargins(8, 0, 8, 0);
    bar->setSpacing(2);

    auto *newButton = UiKit::iconButton(QStringLiteral("plus"),
                                        QStringLiteral("新建 (Ctrl+N)"), m_scaffold, 32,
                                        16);
    auto *openButton = UiKit::iconButton(QStringLiteral("folder-open"),
                                         QStringLiteral("打开 (Ctrl+O)"), m_scaffold, 32,
                                         16);
    auto *saveButton = UiKit::iconButton(QStringLiteral("save"),
                                         QStringLiteral("保存 (Ctrl+S)"), m_scaffold, 32,
                                         16);
    m_readButton = UiKit::iconButton(QStringLiteral("eye"),
                                     QStringLiteral("切换到阅读模式"), m_scaffold, 32,
                                     16);
    auto *tutorialButton = UiKit::iconButton(QStringLiteral("help"),
                                             QStringLiteral("Markdown 全套教程"),
                                             m_scaffold, 32, 16);
    auto *moreButton = UiKit::iconButton(QStringLiteral("more"),
                                         QStringLiteral("更多"), m_scaffold, 32, 16);

    bar->addWidget(newButton);
    bar->addWidget(openButton);
    bar->addWidget(saveButton);
    bar->addWidget(m_readButton);
    bar->addWidget(tutorialButton);
    bar->addWidget(moreButton);
    bar->addStretch(1);

    auto *hint = new QLabel(QStringLiteral("Markdown · 实时预览"), m_scaffold);
    hint->setObjectName(QStringLiteral("SettingsNote"));
    bar->addWidget(hint);

    m_editor = new QPlainTextEdit(this);
    m_editor->setObjectName(QStringLiteral("MarkdownEditor"));
    m_editor->setFrameShape(QFrame::NoFrame);
    m_editor->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    m_editor->setPlaceholderText(QStringLiteral("在这里输入 Markdown…"));
    QFont editorFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    editorFont.setPixelSize(13);
    m_editor->setFont(editorFont);
    m_editor->setTabStopDistance(QFontMetricsF(editorFont).horizontalAdvance(QLatin1Char(' '))
                                 * 4);
    new MarkdownHighlighter(m_editor->document());
    connect(m_editor->verticalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int) { onEditorScroll(); });

    m_previewPane = new QWidget(this);
    m_previewPane->setObjectName(QStringLiteral("MarkdownPreviewPane"));
    m_previewPane->setAttribute(Qt::WA_StyledBackground, true);
    auto *previewLayout = new QVBoxLayout(m_previewPane);
    // Keep the native WebView2 surface away from both splitter handles so it
    // cannot steal mouse events intended for the handles.
    previewLayout->setContentsMargins(4, 0, 4, 0);
    previewLayout->setSpacing(0);

    m_previewPlaceholder = new QLabel(QStringLiteral("开始输入以预览"), m_previewPane);
    m_previewPlaceholder->setObjectName(QStringLiteral("MarkdownPlaceholder"));
    m_previewPlaceholder->setAlignment(Qt::AlignCenter);
    m_previewPlaceholder->setWordWrap(true);
    previewLayout->addWidget(m_previewPlaceholder, 1);

    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setObjectName(QStringLiteral("MarkdownSplit"));
    m_splitter->setAttribute(Qt::WA_StyledBackground, true);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->setHandleWidth(10);
    m_splitter->addWidget(m_editor);
    m_splitter->addWidget(m_previewPane);
    m_splitter->setStretchFactor(0, 1);
    m_splitter->setStretchFactor(1, 1);
    connect(m_splitter, &QSplitter::splitterMoved, this, [this] {
        if (m_readMode)
            return;
        const QList<int> sizes = m_splitter->sizes();
        const int total = sizes.value(0) + sizes.value(1);
        if (total > 0)
            m_splitRatio = qBound(0.1, double(sizes.value(0)) / total, 0.9);
    });
    m_scaffold->content()->addWidget(m_splitter, 1);
    setupFindBar();
    m_scaffold->content()->insertWidget(0, m_findBar);

    m_previewTimer = new QTimer(this);
    m_previewTimer->setSingleShot(true);
    m_previewTimer->setInterval(180);
    connect(m_previewTimer, &QTimer::timeout, this, &MarkdownTool::renderPreview);

    m_autoSaveTimer = new QTimer(this);
    m_autoSaveTimer->setSingleShot(true);
    m_autoSaveTimer->setInterval(1500);
    connect(m_autoSaveTimer, &QTimer::timeout, this, &MarkdownTool::saveSilently);

    m_recoveryTimer = new QTimer(this);
    m_recoveryTimer->setSingleShot(true);
    m_recoveryTimer->setInterval(1200);
    connect(m_recoveryTimer, &QTimer::timeout, this, &MarkdownTool::writeRecovery);

    connect(newButton, &SvgButton::clicked, this, &MarkdownTool::newFile);
    connect(openButton, &SvgButton::clicked, this, &MarkdownTool::openDialog);
    connect(saveButton, &SvgButton::clicked, this, &MarkdownTool::save);
    connect(m_readButton, &SvgButton::clicked, this,
            [this] { setReadMode(!m_readMode); });
    connect(tutorialButton, &SvgButton::clicked, this,
            &MarkdownTool::openTutorialInNewTab);

    auto *menu = new QMenu(m_scaffold);
    QAction *tutorialAction = menu->addAction(QStringLiteral("Markdown 全套教程"));
    menu->addSeparator();
    QAction *saveAsAction = menu->addAction(QStringLiteral("另存为…"));
    QAction *revealAction = menu->addAction(QStringLiteral("在文件管理器中显示"));
    connect(tutorialAction, &QAction::triggered, this,
            &MarkdownTool::openTutorialInNewTab);
    connect(saveAsAction, &QAction::triggered, this, &MarkdownTool::saveAs);
    connect(revealAction, &QAction::triggered, this, [this] {
        if (m_path.isEmpty())
            return;
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(m_path).absolutePath()));
    });

    menu->addSeparator();
    QAction *syncScrollAction = menu->addAction(QStringLiteral("同步滚动"));
    syncScrollAction->setCheckable(true);
    syncScrollAction->setChecked(m_syncScroll);
    connect(syncScrollAction, &QAction::toggled, this, [this](bool checked) {
        m_syncScroll = checked;
        QSettings().setValue(QStringLiteral("markdown/syncScroll"), checked);
        if (!checked)
            m_scrollSyncGuard = false;
    });

    QAction *findAction = menu->addAction(QStringLiteral("查找/替换…"));
    connect(findAction, &QAction::triggered, this, [this] { showFindBar(true); });

    menu->addSeparator();
    QAction *exportHtmlAction = menu->addAction(QStringLiteral("导出 HTML…"));
    QAction *exportPdfAction = menu->addAction(QStringLiteral("导出 PDF…"));
    QAction *printAction = menu->addAction(QStringLiteral("打印…"));
    connect(exportHtmlAction, &QAction::triggered, this, &MarkdownTool::exportHtml);
    connect(exportPdfAction, &QAction::triggered, this, &MarkdownTool::exportPdf);
    connect(printAction, &QAction::triggered, this, &MarkdownTool::printPreview);

    menu->addSeparator();
    QAction *autoSaveAction = menu->addAction(QStringLiteral("自动保存"));
    autoSaveAction->setCheckable(true);
    autoSaveAction->setChecked(m_autoSave);
    connect(autoSaveAction, &QAction::toggled, this, [this](bool checked) {
        m_autoSave = checked;
        QSettings().setValue(QStringLiteral("markdown/autoSave"), checked);
        if (checked && m_dirty && !m_path.isEmpty())
            m_autoSaveTimer->start();
        else if (!checked)
            m_autoSaveTimer->stop();
    });

    m_recentMenu = menu->addMenu(QStringLiteral("最近文件"));
    updateRecentMenu();

    menu->addSeparator();
    QMenu *readingMenu = menu->addMenu(QStringLiteral("阅读设置"));
    QAction *lightAction = readingMenu->addAction(QStringLiteral("浅色预览"));
    lightAction->setCheckable(true);
    lightAction->setChecked(m_lightPreview);
    connect(lightAction, &QAction::toggled, this, [this](bool checked) {
        m_lightPreview = checked;
        QSettings().setValue(QStringLiteral("markdown/lightPreview"), checked);
        applyPreviewSettings();
    });

    readingMenu->addSeparator();
    QMenu *fontMenu = readingMenu->addMenu(QStringLiteral("预览字号"));
    auto *fontGroup = new QActionGroup(this);
    const int fontSizes[] = {12, 14, 16, 18, 20};
    for (int size : fontSizes) {
        QAction *action = fontMenu->addAction(QStringLiteral("%1 px").arg(size));
        action->setCheckable(true);
        action->setChecked(size == m_previewFontSize);
        fontGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, size] {
            m_previewFontSize = size;
            QSettings().setValue(QStringLiteral("markdown/previewFontSize"), size);
            applyPreviewSettings();
        });
    }

    QMenu *widthMenu = readingMenu->addMenu(QStringLiteral("阅读宽度"));
    auto *widthGroup = new QActionGroup(this);
    const struct {
        const char *label;
        int width;
    } widths[] = {
        {"窄 (760)", 760},
        {"标准 (860)", 860},
        {"宽 (940)", 940},
        {"超宽 (1100)", 1100},
        {"全宽", 0}
    };
    for (const auto &entry : widths) {
        QAction *action = widthMenu->addAction(QString::fromUtf8(entry.label));
        action->setCheckable(true);
        action->setChecked(entry.width == m_previewWidth);
        widthGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, width = entry.width] {
            m_previewWidth = width;
            QSettings().setValue(QStringLiteral("markdown/previewWidth"), width);
            applyPreviewSettings();
        });
    }
    connect(moreButton, &SvgButton::clicked, this, [this, moreButton, menu] {
        const int x = qMax(0, moreButton->width() - menu->sizeHint().width());
        menu->popup(moreButton->mapToGlobal(QPoint(x, moreButton->height() + 4)));
    });

    auto addShortcut = [this](const QKeySequence &sequence, auto handler) {
        auto *shortcut = new QShortcut(sequence, this);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        connect(shortcut, &QShortcut::activated, this, handler);
    };
    addShortcut(QKeySequence::New, &MarkdownTool::newFile);
    addShortcut(QKeySequence::Open, &MarkdownTool::openDialog);
    addShortcut(QKeySequence::Save, [this] { save(); });
    addShortcut(QKeySequence::SaveAs, [this] { saveAs(); });
    addShortcut(QKeySequence(QStringLiteral("Ctrl+E")), [this] {
        setReadMode(!m_readMode);
    });
    addShortcut(QKeySequence::Find, [this] { showFindBar(false); });
    addShortcut(QKeySequence::Replace, [this] { showFindBar(true); });
    addShortcut(QKeySequence(QStringLiteral("F3")), [this] { findNext(false); });
    addShortcut(QKeySequence(QStringLiteral("Shift+F3")), [this] { findNext(true); });
    addShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+E")), [this] { exportHtml(); });
    addShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+D")), [this] { exportPdf(); });
    addShortcut(QKeySequence::Print, [this] { printPreview(); });

    auto *escapeShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    escapeShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escapeShortcut, &QShortcut::activated, this, [this] {
        if (m_findBar && m_findBar->isVisible())
            hideFindBar();
    });

    connect(m_editor, &QPlainTextEdit::textChanged, this, [this] {
        if (m_loading)
            return;
        ensurePageHooks();
        setDirty(true);
        updateFooter();
        schedulePreview();
        if (m_findBar && m_findBar->isVisible() && m_findHighlightTimer)
            m_findHighlightTimer->start();
        if (m_autoSave && !m_path.isEmpty())
            m_autoSaveTimer->start();
        m_recoveryTimer->start();
    });

    setDirty(false);
    updateFooter();
    QTimer::singleShot(0, this, [this] {
        ensurePageHooks();
        updateTitle();
        if (!m_editor->toPlainText().isEmpty())
            schedulePreview();
    });

    const QString initialPath = qEnvironmentVariable("MYTOOL_MARKDOWN_OPEN");
    if (!initialPath.isEmpty() && !g_initialMarkdownOpened) {
        g_initialMarkdownOpened = true;
        QTimer::singleShot(0, this,
                           [this, initialPath] { openFile(initialPath); });
    }
    QTimer::singleShot(300, this, &MarkdownTool::checkRecovery);
}

void MarkdownTool::ensurePageHooks()
{
    if (m_pageHooks)
        return;
    if (auto *page = ToolPage::of(this)) {
        page->setCloseGuard([this] { return maybeSave(); });
        m_pageHooks = true;
        updateTitle();
    }
}

void MarkdownTool::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    ensurePageHooks();
    if (m_readMode) {
        if (!m_editor->toPlainText().isEmpty()) {
            ensurePreviewHost();
            schedulePreview();
        }
    } else {
        m_editor->setFocus(Qt::OtherFocusReason);
    }
}

void MarkdownTool::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_readMode || !m_splitter)
        return;
    const int total = m_splitter->width();
    if (total <= 0)
        return;
    const int editor = qBound(1, qRound(total * m_splitRatio),
                              qMax(1, total - 1));
    m_splitter->setSizes({editor, qMax(0, total - editor)});
}

void MarkdownTool::ensurePreviewHost()
{
    if (m_previewHost)
        return;

    QString htmlPath;
    if (!ensurePreviewAssets(&htmlPath)) {
        m_previewPlaceholder->setText(
            QStringLiteral("Markdown 预览资源初始化失败"));
        m_previewPlaceholder->show();
        return;
    }

    m_previewHost = new WebView2Host(m_previewPane);
    m_previewHost->setInterceptShortcuts(false);
    m_previewHost->setBackgroundColor(QColor(QStringLiteral("#10151c")));
    if (auto *layout = qobject_cast<QVBoxLayout *>(m_previewPane->layout()))
        layout->addWidget(m_previewHost, 1);
    m_previewPlaceholder->hide();

    connect(m_previewHost, &WebView2Host::loadingChanged, this, [this](bool loading) {
        if (loading)
            return;
        m_previewReady = true;
        applyPreviewSettings();
        updatePreviewBase();
        if (!m_editor->toPlainText().isEmpty())
            renderPreview();
    });
    connect(m_previewHost, &WebView2Host::errorOccurred, this,
            [this](const QString &message) {
                m_previewReady = false;
                m_previewHost->hide();
                m_previewPlaceholder->setText(
                    QStringLiteral("Markdown 预览不可用：%1").arg(message));
                m_previewPlaceholder->show();
            });
    connect(m_previewHost, &WebView2Host::newWindowRequested, this,
            [](const QUrl &url) { QDesktopServices::openUrl(url); });
    connect(m_previewHost, &WebView2Host::webMessageReceived, this,
            &MarkdownTool::handlePreviewMessage);
    connect(m_previewHost, &WebView2Host::pdfExportFinished, this,
            [this](bool success, const QString &path, const QString &error) {
                if (success) {
                    QMessageBox::information(
                        this, QStringLiteral("导出 PDF"),
                        QStringLiteral("已导出到：\n%1")
                            .arg(QDir::toNativeSeparators(path)));
                } else {
                    QMessageBox::warning(this, QStringLiteral("导出 PDF"),
                                         error.isEmpty() ? QStringLiteral("导出失败")
                                                         : error);
                }
            });

    m_previewHost->initialize(QUrl::fromLocalFile(htmlPath));
}

void MarkdownTool::setupFindBar()
{
    m_findBar = new QWidget(this);
    m_findBar->setObjectName(QStringLiteral("MarkdownFindBar"));
    auto *layout = new QVBoxLayout(m_findBar);
    layout->setContentsMargins(8, 6, 8, 6);
    layout->setSpacing(6);

    auto *findRow = new QHBoxLayout;
    findRow->setContentsMargins(0, 0, 0, 0);
    findRow->setSpacing(6);
    m_findInput = new QLineEdit(m_findBar);
    m_findInput->setObjectName(QStringLiteral("MarkdownFindInput"));
    m_findInput->setPlaceholderText(QStringLiteral("查找"));
    m_findInput->setClearButtonEnabled(true);
    m_findInput->setMinimumWidth(180);
    findRow->addWidget(m_findInput, 1);

    auto makeButton = [this](const QString &text) {
        auto *button = new QPushButton(text, m_findBar);
        button->setObjectName(QStringLiteral("MarkdownFindButton"));
        button->setCursor(Qt::PointingHandCursor);
        return button;
    };
    auto *prevButton = makeButton(QStringLiteral("上一个"));
    auto *nextButton = makeButton(QStringLiteral("下一个"));
    auto *closeButton = makeButton(QStringLiteral("×"));
    closeButton->setFixedWidth(30);
    findRow->addWidget(prevButton);
    findRow->addWidget(nextButton);
    findRow->addWidget(closeButton);

    m_findStatus = new QLabel(m_findBar);
    m_findStatus->setObjectName(QStringLiteral("MarkdownFindStatus"));
    m_findStatus->setMinimumWidth(60);
    findRow->addWidget(m_findStatus);
    layout->addLayout(findRow);

    m_replaceRow = new QWidget(m_findBar);
    auto *replaceLayout = new QHBoxLayout(m_replaceRow);
    replaceLayout->setContentsMargins(0, 0, 0, 0);
    replaceLayout->setSpacing(6);
    m_replaceInput = new QLineEdit(m_replaceRow);
    m_replaceInput->setObjectName(QStringLiteral("MarkdownFindInput"));
    m_replaceInput->setPlaceholderText(QStringLiteral("替换为"));
    replaceLayout->addWidget(m_replaceInput, 1);
    auto *replaceButton = makeButton(QStringLiteral("替换"));
    auto *replaceAllButton = makeButton(QStringLiteral("全部替换"));
    replaceLayout->addWidget(replaceButton);
    replaceLayout->addWidget(replaceAllButton);
    layout->addWidget(m_replaceRow);

    m_findBar->hide();

    m_findHighlightTimer = new QTimer(this);
    m_findHighlightTimer->setSingleShot(true);
    m_findHighlightTimer->setInterval(120);
    connect(m_findHighlightTimer, &QTimer::timeout,
            this, &MarkdownTool::updateFindHighlights);

    connect(m_findInput, &QLineEdit::textChanged, this, [this] {
        m_findStatus->clear();
        m_findHighlightTimer->start();
    });
    connect(m_findInput, &QLineEdit::returnPressed, this, [this] { findNext(false); });
    connect(prevButton, &QPushButton::clicked, this, [this] { findNext(true); });
    connect(nextButton, &QPushButton::clicked, this, [this] { findNext(false); });
    connect(closeButton, &QPushButton::clicked, this, &MarkdownTool::hideFindBar);
    connect(m_replaceInput, &QLineEdit::returnPressed, this, &MarkdownTool::replaceCurrent);
    connect(replaceButton, &QPushButton::clicked, this, &MarkdownTool::replaceCurrent);
    connect(replaceAllButton, &QPushButton::clicked, this, &MarkdownTool::replaceAll);
}

void MarkdownTool::showFindBar(bool replaceMode)
{
    if (m_readMode)
        setReadMode(false);
    if (!m_findBar)
        return;

    m_replaceRow->setVisible(replaceMode);
    m_findBar->show();
    const QString selected = m_editor->textCursor().selectedText();
    if (!selected.isEmpty() && !selected.contains(QChar::ParagraphSeparator))
        m_findInput->setText(selected);
    m_findInput->setFocus(Qt::ShortcutFocusReason);
    m_findInput->selectAll();
    m_findStatus->clear();
    updateFindHighlights();
}

void MarkdownTool::hideFindBar()
{
    if (!m_findBar)
        return;
    m_findBar->hide();
    clearFindHighlights();
    m_editor->setFocus(Qt::OtherFocusReason);
}

void MarkdownTool::findNext(bool backward)
{
    if (!m_findBar)
        return;
    if (!m_findBar->isVisible()) {
        showFindBar(false);
        return;
    }
    findNextMatch(backward);
}

bool MarkdownTool::findNextMatch(bool backward)
{
    const QString query = m_findInput->text();
    if (query.isEmpty()) {
        clearFindHighlights();
        return false;
    }

    QTextDocument::FindFlags flags;
    if (backward)
        flags |= QTextDocument::FindBackward;

    bool found = m_editor->find(query, flags);
    if (!found) {
        QTextCursor cursor = m_editor->textCursor();
        cursor.movePosition(backward ? QTextCursor::End : QTextCursor::Start);
        m_editor->setTextCursor(cursor);
        found = m_editor->find(query, flags);
    }
    if (!found) {
        m_findStatus->setText(QStringLiteral("未找到"));
        return false;
    }

    m_findStatus->clear();
    updateFindHighlights();
    return true;
}

void MarkdownTool::replaceCurrent()
{
    if (!m_findInput || !m_replaceInput)
        return;
    const QString query = m_findInput->text();
    if (query.isEmpty())
        return;

    QTextCursor cursor = m_editor->textCursor();
    if (!cursor.hasSelection()
        || cursor.selectedText().compare(query, Qt::CaseInsensitive) != 0) {
        if (!findNextMatch(false))
            return;
        cursor = m_editor->textCursor();
    }
    cursor.insertText(m_replaceInput->text());
    findNextMatch(false);
}

void MarkdownTool::replaceAll()
{
    if (!m_findInput || !m_replaceInput)
        return;
    const QString query = m_findInput->text();
    if (query.isEmpty())
        return;

    const QString replacement = m_replaceInput->text();
    QTextCursor cursor(m_editor->document());
    cursor.beginEditBlock();
    int count = 0;
    while (count < 50000) {
        QTextCursor found = m_editor->document()->find(query, cursor);
        if (found.isNull())
            break;
        found.insertText(replacement);
        cursor = found;
        ++count;
    }
    cursor.endEditBlock();
    m_findStatus->setText(QStringLiteral("已替换 %1 处").arg(count));
    updateFindHighlights();
}

void MarkdownTool::updateFindHighlights()
{
    if (!m_editor || !m_findBar || !m_findBar->isVisible()
        || !m_findInput || m_findInput->text().isEmpty()) {
        clearFindHighlights();
        return;
    }

    const QString query = m_findInput->text();
    QList<QTextEdit::ExtraSelection> selections;
    QTextCharFormat format;
    format.setBackground(QColor(138, 180, 248, 48));
    QTextCursor cursor(m_editor->document());
    for (int count = 0; count < 500; ++count) {
        const QTextCursor found = m_editor->document()->find(query, cursor);
        if (found.isNull())
            break;
        QTextEdit::ExtraSelection selection;
        selection.cursor = found;
        selection.format = format;
        selections.append(selection);
        cursor.setPosition(found.selectionEnd());
    }
    m_editor->setExtraSelections(selections);
    if (selections.isEmpty())
        m_findStatus->setText(QStringLiteral("未找到"));
}

void MarkdownTool::clearFindHighlights()
{
    if (m_editor)
        m_editor->setExtraSelections({});
    if (m_findStatus)
        m_findStatus->clear();
}

void MarkdownTool::onEditorScroll()
{
    if (!m_syncScroll || m_scrollSyncGuard || m_readMode
        || !m_previewReady || !m_previewHost) {
        return;
    }

    QScrollBar *bar = m_editor->verticalScrollBar();
    const int range = bar->maximum() - bar->minimum();
    if (range <= 0)
        return;

    const double ratio = double(bar->value() - bar->minimum()) / range;
    m_scrollSyncGuard = true;
    m_previewHost->executeScript(
        QStringLiteral("window.setScrollRatio(%1);").arg(ratio, 0, 'f', 6));
    QTimer::singleShot(40, this, [this] { m_scrollSyncGuard = false; });
}

void MarkdownTool::schedulePreview()
{
    if (m_editor->toPlainText().isEmpty() && !m_previewHost)
        return;
    m_previewTimer->start();
}

void MarkdownTool::renderPreview()
{
    const QString text = m_editor->toPlainText();
    if (text.isEmpty()) {
        if (m_previewHost) {
            m_previewHost->hide();
            m_previewPlaceholder->setText(QStringLiteral("开始输入以预览"));
            m_previewPlaceholder->show();
        }
        return;
    }

    ensurePreviewHost();
    if (!m_previewReady)
        return;

    m_previewHost->show();
    m_previewPlaceholder->hide();

    QJsonArray array;
    array.append(text);
    const QByteArray json = QJsonDocument(array).toJson(QJsonDocument::Compact);
    const QString literal = QString::fromUtf8(json.mid(1, json.size() - 2));
    m_previewHost->executeScript(
        QStringLiteral("window.renderMarkdown(%1);").arg(literal));
}

bool MarkdownTool::ensurePreviewAssets(QString *htmlPath)
{
    const QStringList styles = {
        QStringLiteral("github-dark.min.css"),
        QStringLiteral("preview.css")
    };
    const QStringList printStyles = {
        QStringLiteral("github-light.min.css")
    };
    const QStringList scripts = {
        QStringLiteral("markdown-it.min.js"),
        QStringLiteral("markdown-it-task-lists.min.js"),
        QStringLiteral("markdown-it-footnote.min.js"),
        QStringLiteral("markdown-it-deflist.min.js"),
        QStringLiteral("markdown-it-abbr.min.js"),
        QStringLiteral("markdown-it-mark.min.js"),
        QStringLiteral("markdown-it-sub.min.js"),
        QStringLiteral("markdown-it-sup.min.js"),
        QStringLiteral("markdown-it-emoji.min.js"),
        QStringLiteral("markdown-it-anchor.js"),
        QStringLiteral("markdown-it-container.min.js"),
        QStringLiteral("highlight.min.js"),
        QStringLiteral("dompurify.min.js"),
        QStringLiteral("mathjax-config.js"),
        QStringLiteral("mathjax-tex-svg.js"),
        QStringLiteral("mermaid.min.js"),
        QStringLiteral("preview.js")
    };
    const QStringList assets = styles + printStyles + scripts;

    const QString directory = previewAssetsDirectory();
    if (!QDir().mkpath(directory))
        return false;

    QCryptographicHash hash(QCryptographicHash::Sha1);
    hash.addData(QByteArray::number(kPreviewAssetsVersion));
    for (const QString &name : assets) {
        QFile file(QStringLiteral(":/markdown/") + name);
        if (!file.open(QIODevice::ReadOnly))
            return false;
        hash.addData(file.readAll());
    }
    const QString signature = QString::fromLatin1(hash.result().toHex());

    bool current = true;
    QFile marker(directory + QStringLiteral("/version.txt"));
    if (!marker.open(QIODevice::ReadOnly)
        || QString::fromLatin1(marker.readAll()).trimmed() != signature) {
        current = false;
    }
    if (current) {
        for (const QString &name : assets) {
            if (!QFileInfo::exists(directory + QLatin1Char('/') + name)) {
                current = false;
                break;
            }
        }
    }

    if (!current) {
        for (const QString &name : assets) {
            if (!writeResourceFile(QStringLiteral(":/markdown/") + name,
                                   directory + QLatin1Char('/') + name)) {
                return false;
            }
        }
        QSaveFile version(directory + QStringLiteral("/version.txt"));
        if (version.open(QIODevice::WriteOnly)) {
            version.write(signature.toLatin1());
            version.commit();
        }
    }

    QString html = QStringLiteral(
        "<!doctype html><html><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">");
    html += QStringLiteral(
        "<link id=\"hljs-dark\" rel=\"stylesheet\" href=\"github-dark.min.css\">"
        "<link rel=\"stylesheet\" href=\"preview.css\">");
    for (const QString &name : printStyles)
        html += QStringLiteral("<link rel=\"stylesheet\" href=\"%1\" media=\"print\">").arg(name);
    html += QStringLiteral(
        "<link id=\"hljs-light\" rel=\"stylesheet\" href=\"github-light.min.css\" disabled>");
    html += QStringLiteral("</head><body><div id=\"content\"></div>");
    for (const QString &name : scripts)
        html += QStringLiteral("<script src=\"%1\"></script>").arg(name);
    html += QStringLiteral("</body></html>");

    const QString pagePath = directory + QStringLiteral("/preview.html");
    QSaveFile page(pagePath);
    if (!page.open(QIODevice::WriteOnly))
        return false;
    const QByteArray pageData = html.toUtf8();
    if (page.write(pageData) != pageData.size() || !page.commit())
        return false;

    *htmlPath = pagePath;
    return true;
}

void MarkdownTool::updatePreviewBase()
{
    if (!m_previewHost)
        return;

    QString base;
    if (!m_path.isEmpty()) {
        QString directory = QFileInfo(m_path).absolutePath();
        if (!directory.endsWith(QLatin1Char('/')))
            directory += QLatin1Char('/');
        base = QUrl::fromLocalFile(directory).toString();
    }

    QJsonArray array;
    array.append(base);
    const QByteArray json = QJsonDocument(array).toJson(QJsonDocument::Compact);
    const QString literal = QString::fromUtf8(json.mid(1, json.size() - 2));
    m_previewHost->executeScript(QStringLiteral("window.setPreviewBase(%1);").arg(literal));
}

void MarkdownTool::applyPreviewSettings()
{
    if (!m_previewHost || !m_previewReady)
        return;

    m_previewHost->executeScript(
        QStringLiteral("window.setPreviewTheme(%1);")
            .arg(m_lightPreview ? QStringLiteral("true") : QStringLiteral("false")));
    m_previewHost->executeScript(
        QStringLiteral("window.setPreviewFontSize(%1);").arg(m_previewFontSize));
    m_previewHost->executeScript(
        QStringLiteral("window.setPreviewWidth(%1);").arg(m_previewWidth));
}

void MarkdownTool::handlePreviewMessage(const QString &json)
{
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8());
    if (!document.isObject())
        return;

    const QJsonObject message = document.object();
    const QString type = message.value(QStringLiteral("type")).toString();
    if (type == QStringLiteral("toggle-task")) {
        const int line = message.value(QStringLiteral("line")).toInt(-1);
        const bool checked = message.value(QStringLiteral("checked")).toBool();
        if (line >= 0)
            setTaskChecked(line, checked);
    } else if (type == QStringLiteral("open-link")) {
        openPreviewLink(message.value(QStringLiteral("href")).toString());
    } else if (type == QStringLiteral("preview-scroll")) {
        if (!m_syncScroll || m_scrollSyncGuard)
            return;
        const double ratio = qBound(0.0,
                                    message.value(QStringLiteral("ratio")).toDouble(),
                                    1.0);
        QScrollBar *bar = m_editor->verticalScrollBar();
        const int range = bar->maximum() - bar->minimum();
        if (range <= 0)
            return;
        m_scrollSyncGuard = true;
        bar->setValue(bar->minimum() + qRound(ratio * range));
        QTimer::singleShot(40, this, [this] { m_scrollSyncGuard = false; });
    } else if (type == QStringLiteral("html-export")) {
        if (m_pendingHtmlExportPath.isEmpty())
            return;
        const QString path = m_pendingHtmlExportPath;
        m_pendingHtmlExportPath.clear();
        writeHtmlExport(path, message.value(QStringLiteral("html")).toString());
    } else if (type == QStringLiteral("copy-code")) {
        QApplication::clipboard()->setText(
            message.value(QStringLiteral("text")).toString());
    }
}

void MarkdownTool::setTaskChecked(int line, bool checked)
{
    QTextBlock block = m_editor->document()->findBlockByNumber(line);
    if (!block.isValid())
        return;

    const QString text = block.text();
    static const QRegularExpression taskPattern(
        QStringLiteral(R"(^(\s*(?:>\s*)*[-*+]\s+\[)([ xX])(\]))"));
    const QRegularExpressionMatch match = taskPattern.match(text);
    if (!match.hasMatch())
        return;

    const QChar current = text.at(match.capturedStart(2));
    const QChar desired = checked ? QLatin1Char('x') : QLatin1Char(' ');
    if (current == desired || (checked && current == QLatin1Char('X')))
        return;

    QTextCursor cursor(block);
    cursor.setPosition(block.position() + match.capturedStart(2));
    cursor.setPosition(block.position() + match.capturedEnd(2),
                       QTextCursor::KeepAnchor);
    cursor.insertText(desired);
}

void MarkdownTool::openPreviewLink(const QString &href)
{
    if (href.isEmpty() || m_path.isEmpty())
        return;

    const QUrl base = QUrl::fromLocalFile(QFileInfo(m_path).absoluteFilePath());
    const QUrl target = QDir::isAbsolutePath(href)
        ? QUrl::fromLocalFile(href)
        : base.resolved(QUrl(href));
    if (!target.isLocalFile()) {
        QDesktopServices::openUrl(target);
        return;
    }

    const QString path = QFileInfo(target.toLocalFile()).absoluteFilePath();
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QStringLiteral("md") || suffix == QStringLiteral("markdown")
        || suffix == QStringLiteral("mdown") || suffix == QStringLiteral("mkd")) {
        if (maybeSave())
            openFile(path);
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void MarkdownTool::exportHtml()
{
    if (!m_previewHost || !m_previewReady
        || m_editor->toPlainText().trimmed().isEmpty()) {
        QMessageBox::information(this, QStringLiteral("导出 HTML"),
                                 QStringLiteral("预览尚未就绪或没有可导出的内容。"));
        return;
    }

    const QString directory = m_path.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
        : QFileInfo(m_path).absolutePath();
    const QString name = m_path.isEmpty()
        ? QStringLiteral("untitled.html")
        : QFileInfo(m_path).completeBaseName() + QStringLiteral(".html");
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出 HTML"), QDir(directory).filePath(name),
        QStringLiteral("HTML 文件 (*.html)"));
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += QStringLiteral(".html");

    m_pendingHtmlExportPath = path;
    m_previewHost->executeScript(QStringLiteral("window.prepareHtmlExport();"));
}

void MarkdownTool::exportPdf()
{
    if (!m_previewHost || !m_previewReady
        || m_editor->toPlainText().trimmed().isEmpty()) {
        QMessageBox::information(this, QStringLiteral("导出 PDF"),
                                 QStringLiteral("预览尚未就绪或没有可导出的内容。"));
        return;
    }

    const QString directory = m_path.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
        : QFileInfo(m_path).absolutePath();
    const QString name = m_path.isEmpty()
        ? QStringLiteral("untitled.pdf")
        : QFileInfo(m_path).completeBaseName() + QStringLiteral(".pdf");
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出 PDF"), QDir(directory).filePath(name),
        QStringLiteral("PDF 文件 (*.pdf)"));
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += QStringLiteral(".pdf");

    m_previewHost->printToPdf(path);
}

void MarkdownTool::printPreview()
{
    if (!m_previewHost || !m_previewReady) {
        QMessageBox::information(this, QStringLiteral("打印"),
                                 QStringLiteral("预览尚未就绪。"));
        return;
    }

    QString error;
    if (!m_previewHost->showPrintUi(&error))
        QMessageBox::warning(this, QStringLiteral("打印"), error);
}

bool MarkdownTool::writeHtmlExport(const QString &path, const QString &html)
{
    if (html.isEmpty())
        return false;

    const QString darkCss = readBundledText(QStringLiteral("github-dark.min.css"));
    const QString previewCss = readBundledText(QStringLiteral("preview.css"));
    const QString title = m_path.isEmpty() ? QStringLiteral("Markdown")
                                           : QFileInfo(m_path).completeBaseName();

    QString page = QStringLiteral(
        "<!doctype html><html><head><meta charset=\"utf-8\"><title>%1</title>")
                       .arg(title.toHtmlEscaped());
    if (!m_path.isEmpty()) {
        QString directory = QFileInfo(m_path).absolutePath();
        if (!directory.endsWith(QLatin1Char('/')))
            directory += QLatin1Char('/');
        page += QStringLiteral("<base href=\"%1\">")
                    .arg(QUrl::fromLocalFile(directory).toString().toHtmlEscaped());
    }
    page += QStringLiteral("<style>%1\n%2</style></head><body>")
                .arg(darkCss, previewCss);
    page += html;
    page += QStringLiteral("</body></html>");

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, QStringLiteral("导出 HTML"), file.errorString());
        return false;
    }
    const QByteArray data = page.toUtf8();
    if (file.write(data) != data.size() || !file.commit()) {
        QMessageBox::warning(this, QStringLiteral("导出 HTML"), file.errorString());
        return false;
    }

    QMessageBox::information(
        this, QStringLiteral("导出 HTML"),
        QStringLiteral("已导出到：\n%1").arg(QDir::toNativeSeparators(path)));
    return true;
}

void MarkdownTool::updateRecentMenu()
{
    if (!m_recentMenu)
        return;

    m_recentMenu->clear();
    const QStringList files =
        QSettings().value(QStringLiteral("markdown/recentFiles")).toStringList();
    if (files.isEmpty()) {
        QAction *empty = m_recentMenu->addAction(QStringLiteral("暂无最近文件"));
        empty->setEnabled(false);
        return;
    }

    for (const QString &file : files) {
        const QFileInfo info(file);
        const QString label = QStringLiteral("%1 — %2")
                                  .arg(info.fileName(),
                                       QDir::toNativeSeparators(info.absolutePath()));
        QAction *action = m_recentMenu->addAction(label);
        action->setToolTip(QDir::toNativeSeparators(file));
        connect(action, &QAction::triggered, this, [this, file] {
            if (!QFileInfo::exists(file)) {
                QMessageBox::warning(this, QStringLiteral("Markdown"),
                                     QStringLiteral("文件不存在：%1").arg(file));
                return;
            }
            openFile(file);
        });
    }

    m_recentMenu->addSeparator();
    QAction *clear = m_recentMenu->addAction(QStringLiteral("清除最近文件"));
    connect(clear, &QAction::triggered, this, [this] {
        QSettings().setValue(QStringLiteral("markdown/recentFiles"), QStringList());
        updateRecentMenu();
    });
}

void MarkdownTool::addRecentFile(const QString &path)
{
    if (path.isEmpty())
        return;

    QSettings settings;
    QStringList files = settings.value(QStringLiteral("markdown/recentFiles")).toStringList();
    files.removeAll(path);
    files.prepend(path);
    while (files.size() > 10)
        files.removeLast();
    settings.setValue(QStringLiteral("markdown/recentFiles"), files);
    updateRecentMenu();
}

void MarkdownTool::saveSilently()
{
    if (!m_autoSave || m_path.isEmpty() || !m_dirty)
        return;

    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly))
        return;
    const QByteArray data = m_editor->toPlainText().toUtf8();
    if (file.write(data) != data.size() || !file.commit())
        return;

    m_editor->document()->setModified(false);
    setDirty(false);
    deleteRecovery();
}

QString MarkdownTool::recoveryFilePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/markdown-recovery.json");
}

void MarkdownTool::deleteRecovery()
{
    QFile::remove(recoveryFilePath());
}

void MarkdownTool::writeRecovery()
{
    if (m_loading)
        return;
    if (!m_dirty || m_editor->toPlainText().isEmpty()) {
        deleteRecovery();
        return;
    }

    QJsonObject object;
    object.insert(QStringLiteral("path"), m_path);
    object.insert(QStringLiteral("text"), m_editor->toPlainText());
    object.insert(QStringLiteral("timestamp"),
                  QDateTime::currentDateTime().toString(Qt::ISODate));

    const QString path = recoveryFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return;
    const QByteArray data = QJsonDocument(object).toJson(QJsonDocument::Compact);
    if (file.write(data) == data.size())
        file.commit();
}

void MarkdownTool::checkRecovery()
{
    if (g_recoveryChecked)
        return;
    g_recoveryChecked = true;

    QFile file(recoveryFilePath());
    if (!file.open(QIODevice::ReadOnly))
        return;

    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject()) {
        deleteRecovery();
        return;
    }

    const QJsonObject object = document.object();
    const QString text = object.value(QStringLiteral("text")).toString();
    if (text.isEmpty()) {
        deleteRecovery();
        return;
    }

    const QString savedPath = object.value(QStringLiteral("path")).toString();
    const QString name = savedPath.isEmpty()
        ? QStringLiteral("未命名.md")
        : QFileInfo(savedPath).fileName();
    const QDateTime when = QDateTime::fromString(
        object.value(QStringLiteral("timestamp")).toString(), Qt::ISODate);
    const QString whenText = when.isValid()
        ? when.toString(QStringLiteral("yyyy-MM-dd HH:mm"))
        : QStringLiteral("未知时间");

    QMessageBox box(
        QMessageBox::Question, QStringLiteral("Markdown"),
        QStringLiteral("发现未保存的 Markdown 草稿：\n%1\n时间：%2\n\n是否恢复？")
            .arg(name, whenText),
        QMessageBox::NoButton, this);
    auto *restore = box.addButton(QStringLiteral("恢复"), QMessageBox::AcceptRole);
    auto *discard = box.addButton(QStringLiteral("丢弃"), QMessageBox::DestructiveRole);
    if (auto *button = qobject_cast<QPushButton *>(restore))
        box.setDefaultButton(button);
    box.setEscapeButton(discard);
    box.exec();

    if (box.clickedButton() == restore) {
        m_path = !savedPath.isEmpty() && QFileInfo::exists(savedPath)
            ? QFileInfo(savedPath).absoluteFilePath()
            : QString();
        m_loading = true;
        m_editor->setPlainText(text);
        m_loading = false;
        m_editor->document()->setModified(true);
        m_editor->moveCursor(QTextCursor::Start);
        setDirty(true);
        ensurePageHooks();
        updateTitle();
        updateFooter();
        schedulePreview();
        if (!m_path.isEmpty())
            addRecentFile(m_path);
        m_recoveryTimer->start();
    }
    deleteRecovery();
}

void MarkdownTool::updateTitle()
{
    QString name = displayName();
    if (m_dirty)
        name += QStringLiteral(" *");
    if (auto *page = ToolPage::of(this))
        page->setTitle(name);
}

void MarkdownTool::updateFooter()
{
    const QString path = m_tutorial && m_path.isEmpty()
        ? QStringLiteral("内置教程")
        : (m_path.isEmpty() ? QStringLiteral("未命名")
                            : QDir::toNativeSeparators(m_path));
    const QString dirty = m_dirty ? QStringLiteral(" · 未保存") : QString();
    m_scaffold->setFooterText(
        QStringLiteral("%1 字符 · %2 行 · %3%4")
            .arg(m_editor->toPlainText().size())
            .arg(m_editor->blockCount())
            .arg(path, dirty));
}

void MarkdownTool::setDirty(bool dirty)
{
    m_dirty = dirty;
    updateTitle();
    updateFooter();
}

void MarkdownTool::newFile()
{
    if (auto *workspace = findWorkspace()) {
        workspace->openToolNewTab(QStringLiteral("markdown"));
        return;
    }

    if (!maybeSave())
        return;

    m_path.clear();
    m_tutorial = false;
    deleteRecovery();
    updatePreviewBase();
    m_loading = true;
    m_editor->clear();
    m_loading = false;
    m_editor->document()->setModified(false);
    if (m_previewHost) {
        m_previewHost->hide();
        m_previewPlaceholder->setText(QStringLiteral("开始输入以预览"));
        m_previewPlaceholder->show();
    }
    setDirty(false);
    updateTitle();
    m_editor->setFocus(Qt::OtherFocusReason);
}

WorkspaceView *MarkdownTool::findWorkspace() const
{
    for (QWidget *widget = parentWidget(); widget; widget = widget->parentWidget()) {
        if (auto *workspace = qobject_cast<WorkspaceView *>(widget))
            return workspace;
    }
    return nullptr;
}

void MarkdownTool::openTutorialInNewTab()
{
    if (auto *workspace = findWorkspace()) {
        workspace->openToolNewTab(
            QStringLiteral("markdown"), [](QWidget *view) {
                if (auto *tool = qobject_cast<MarkdownTool *>(view))
                    tool->loadTutorial();
            });
        return;
    }
    loadTutorial();
}

void MarkdownTool::loadTutorial()
{
    if (!maybeSave())
        return;

    QFile file(QStringLiteral(":/markdown/tutorial.md"));
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, QStringLiteral("Markdown 教程"),
                             QStringLiteral("无法加载内置教程。"));
        return;
    }
    const QString text = QString::fromUtf8(file.readAll());

    m_tutorial = true;
    m_path.clear();
    m_loading = true;
    m_editor->setPlainText(text);
    m_loading = false;
    m_editor->document()->setModified(false);
    m_editor->moveCursor(QTextCursor::Start);
    setDirty(false);
    ensurePageHooks();
    updateTitle();
    updateFooter();
    updatePreviewBase();
    schedulePreview();
    if (!m_readMode)
        m_editor->setFocus(Qt::OtherFocusReason);
}

void MarkdownTool::openDialog()
{
    if (!maybeSave())
        return;

    const QString path = FilePickerDialog::pickFile(
        this, QStringLiteral("打开 Markdown"),
        {QStringLiteral("*.md"), QStringLiteral("*.markdown"),
         QStringLiteral("*.mdown"), QStringLiteral("*.mkd")},
        initialDirectory());
    if (!path.isEmpty())
        openFile(path);
}

void MarkdownTool::openFile(const QString &path)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        QMessageBox::warning(this, QStringLiteral("打开 Markdown"),
                             QStringLiteral("文件不存在：%1").arg(path));
        return;
    }
    if (!maybeSave())
        return;

    QFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, QStringLiteral("打开 Markdown"), file.errorString());
        return;
    }

    QByteArray data = file.readAll();
    if (data.startsWith("\xEF\xBB\xBF"))
        data.remove(0, 3);
    QString text = QString::fromUtf8(data);
    if (text.contains(QChar::ReplacementCharacter)) {
        const QString local = QString::fromLocal8Bit(data);
        if (!local.contains(QChar::ReplacementCharacter))
            text = local;
    }

    m_path = info.absoluteFilePath();
    m_tutorial = false;
    QSettings().setValue(QStringLiteral("markdown/lastDir"), info.absolutePath());
    addRecentFile(m_path);
    updatePreviewBase();

    m_loading = true;
    m_editor->setPlainText(text);
    m_loading = false;
    m_editor->document()->setModified(false);
    m_editor->moveCursor(QTextCursor::Start);
    setDirty(false);
    ensurePageHooks();
    updateTitle();
    updateFooter();
    schedulePreview();

    if (!m_readMode)
        m_editor->setFocus(Qt::OtherFocusReason);
}

bool MarkdownTool::save()
{
    if (m_path.isEmpty())
        return saveAs();

    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, QStringLiteral("保存 Markdown"), file.errorString());
        return false;
    }

    const QByteArray data = m_editor->toPlainText().toUtf8();
    if (file.write(data) != data.size() || !file.commit()) {
        QMessageBox::warning(this, QStringLiteral("保存 Markdown"), file.errorString());
        return false;
    }

    m_editor->document()->setModified(false);
    setDirty(false);
    deleteRecovery();
    return true;
}

bool MarkdownTool::saveAs()
{
    const QString previousPath = m_path;
    const bool wasTutorial = m_tutorial;
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("另存为 Markdown"), initialDirectory(),
        QStringLiteral("Markdown 文件 (*.md *.markdown);;所有文件 (*.*)"));
    if (path.isEmpty())
        return false;
    if (QFileInfo(path).suffix().isEmpty())
        path += QStringLiteral(".md");

    m_path = QFileInfo(path).absoluteFilePath();
    QSettings().setValue(QStringLiteral("markdown/lastDir"),
                         QFileInfo(m_path).absolutePath());
    if (!save()) {
        m_path = previousPath;
        m_tutorial = wasTutorial;
        updateTitle();
        return false;
    }

    m_tutorial = false;
    addRecentFile(m_path);
    updatePreviewBase();
    updateTitle();
    schedulePreview();
    return true;
}

bool MarkdownTool::maybeSave()
{
    if (!m_dirty)
        return true;

    const QMessageBox::StandardButton result = QMessageBox::question(
        this, QStringLiteral("Markdown"),
        QStringLiteral("文件已修改，是否保存？"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);
    if (result == QMessageBox::Cancel)
        return false;
    if (result == QMessageBox::Discard) {
        deleteRecovery();
        return true;
    }
    return save();
}

bool MarkdownTool::coverSwitch()
{
    if (!m_splitter || !isVisible() || !m_splitter->isVisible()
        || m_splitter->size().isEmpty()) {
        return false;
    }

    if (!m_cover)
        m_cover = new MarkdownSwitchCover(this);
    auto *cover = static_cast<MarkdownSwitchCover *>(m_cover);
    if (!cover)
        return false;

    const QPoint global = m_splitter->mapToGlobal(QPoint(0, 0));
    const qint64 area = qint64(m_splitter->width()) * m_splitter->height();
    m_coverHoldMs = area > 1500000 ? 90 : 55;
    cover->showBlank(QRect(global, m_splitter->size()));
    return true;
}

void MarkdownTool::applyReadMode(bool read, bool wasRead)
{
    if (read) {
        if (!wasRead) {
            const QList<int> sizes = m_splitter->sizes();
            if (sizes.size() == 2 && sizes.value(0) > 0 && sizes.value(1) > 0)
                m_editSizes = sizes;
        }
        // Expand the preview before hiding the editor. This gives the native
        // WebView2 surface its final geometry before the splitter hole exists.
        if (m_splitter->width() > 0)
            m_splitter->setSizes({0, m_splitter->width()});
        m_editor->hide();
        if (!m_editor->toPlainText().isEmpty()) {
            ensurePreviewHost();
            schedulePreview();
        }
        m_previewPane->update();
        if (m_previewHost) {
            m_previewHost->raise();
            m_previewHost->update();
            m_previewHost->setFocus(Qt::OtherFocusReason);
        }
    } else {
        m_editor->show();
        const int total = qMax(1, m_splitter->width());
        const int savedSum = m_editSizes.size() == 2
            ? m_editSizes.value(0) + m_editSizes.value(1)
            : 0;
        if (savedSum > 0 && m_editSizes.value(0) < total) {
            const int editorWidth = qBound(
                1, qRound(qreal(m_editSizes.value(0)) * total / savedSum),
                qMax(1, total - 1));
            m_splitter->setSizes({editorWidth, qMax(0, total - editorWidth)});
        } else {
            m_splitter->setSizes({total / 2, total - total / 2});
        }
        m_previewPane->update();
        if (m_previewHost)
            m_previewHost->update();
        m_editor->setFocus(Qt::OtherFocusReason);
    }
}

void MarkdownTool::setReadMode(bool read)
{
    const bool wasRead = m_readMode;
    m_readMode = read;
    if (m_readButton) {
        m_readButton->setToolTip(read ? QStringLiteral("切换到编辑模式")
                                      : QStringLiteral("切换到阅读模式"));
    }

    if (!coverSwitch()) {
        applyReadMode(read, wasRead);
        return;
    }

    const int holdMs = m_coverHoldMs;
    // Let the blank curtain paint before the layout changes, so the resize is
    // never visible even for one frame.
    QTimer::singleShot(16, this, [this, read, wasRead, holdMs] {
        applyReadMode(read, wasRead);
        if (auto *cover = static_cast<MarkdownSwitchCover *>(m_cover))
            cover->holdFor(holdMs);
    });
}

QString MarkdownTool::initialDirectory() const
{
    QSettings settings;
    return settings
        .value(QStringLiteral("markdown/lastDir"),
               QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
        .toString();
}

QString MarkdownTool::displayName() const
{
    if (m_tutorial && m_path.isEmpty())
        return QStringLiteral("Markdown 全套教程");
    return m_path.isEmpty() ? QStringLiteral("未命名.md")
                            : QFileInfo(m_path).fileName();
}

void MarkdownTool::dragEnterEvent(QDragEnterEvent *event)
{
    if (!markdownFromMime(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        return;
    }
    QWidget::dragEnterEvent(event);
}

void MarkdownTool::dropEvent(QDropEvent *event)
{
    const QString path = markdownFromMime(event->mimeData());
    if (!path.isEmpty()) {
        event->acceptProposedAction();
        openFile(path);
        return;
    }
    QWidget::dropEvent(event);
}

ToolInfo makeMarkdownTool()
{
    ToolInfo info;
    info.id = QStringLiteral("markdown");
    info.name = QStringLiteral("Markdown 文档");
    info.description = QStringLiteral("Markdown 编辑与实时预览，支持代码高亮");
    info.category = QStringLiteral("文本");
    info.badge = QStringLiteral("MD");
    info.icon = QStringLiteral("markdown");
    info.scrollable = false;
    info.create = [](QWidget *parent) -> QWidget * { return new MarkdownTool(parent); };
    return info;
}
