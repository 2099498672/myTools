#include "ui/TerminalWidget.h"

#include "core/AnimProbe.h"
#include "ui/IconFactory.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFocusEvent>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QWheelEvent>

#include <utility>

#include <vterm.h>

namespace {

const QColor kDefaultFg(QStringLiteral("#d7e0dc"));
const QColor kDefaultBg(QStringLiteral("#0a0e13"));
constexpr int kMargin = 6;

QString cellText(const VTermScreenCell &cell)
{
    if (cell.width <= 0 || cell.chars[0] > 0x10FFFFu)
        return {};
    QString text;
    for (int i = 0; i < VTERM_MAX_CHARS_PER_CELL && cell.chars[i] != 0; ++i)
        text.append(QString::fromUcs4(&cell.chars[i], 1));
    return text;
}

constexpr int kMaxHistoryLines = 10000;

QColor convertColor(const VTermScreen *screen, const VTermColor &color, const QColor &fallback,
                    bool background)
{
    VTermColor copy = color;
    if (background ? VTERM_COLOR_IS_DEFAULT_BG(&copy) : VTERM_COLOR_IS_DEFAULT_FG(&copy))
        return fallback;

    vterm_screen_convert_color_to_rgb(screen, &copy);
    if (VTERM_COLOR_IS_RGB(&copy))
        return QColor(copy.rgb.red, copy.rgb.green, copy.rgb.blue);
    return fallback;
}

} // namespace

struct TerminalCallbacks {
    static int damage(VTermRect, void *user)
    {
        static_cast<TerminalWidget *>(user)->scheduleRepaint();
        return 1;
    }

    static int moverect(VTermRect, VTermRect, void *user)
    {
        static_cast<TerminalWidget *>(user)->scheduleRepaint();
        return 1;
    }

    static int movecursor(VTermPos pos, VTermPos, int visible, void *user)
    {
        static_cast<TerminalWidget *>(user)->updateCursor(pos.row, pos.col, visible);
        return 1;
    }

    static int settermprop(VTermProp property, VTermValue *value, void *user)
    {
        auto *terminal = static_cast<TerminalWidget *>(user);
        if (property == VTERM_PROP_TITLE) {
            const QByteArray fragment(value->string.str, int(value->string.len));
            terminal->updateTitleFragment(fragment, value->string.initial, value->string.final);
        } else if (property == VTERM_PROP_CURSORVISIBLE) {
            terminal->updateCursor(terminal->m_cursorRow, terminal->m_cursorCol,
                                   value->boolean);
        }
        return 1;
    }

    static int bell(void *user)
    {
        emit static_cast<TerminalWidget *>(user)->bell();
        return 1;
    }

    static int resize(int, int, void *user)
    {
        static_cast<TerminalWidget *>(user)->scheduleRepaint();
        return 1;
    }

    static int pushLine(int cols, const VTermScreenCell *cells, void *user)
    {
        static_cast<TerminalWidget *>(user)->pushHistoryLine(cols, cells);
        return 1;
    }

    static int popLine(int cols, VTermScreenCell *cells, void *user)
    {
        return static_cast<TerminalWidget *>(user)->popHistoryLine(cols, cells);
    }

    static int clearScrollback(void *user)
    {
        static_cast<TerminalWidget *>(user)->clearHistory();
        return 1;
    }
};

namespace {

bool posBefore(const QPoint &a, const QPoint &b)
{
    return a.y() < b.y() || (a.y() == b.y() && a.x() < b.x());
}

const VTermScreenCallbacks kCallbacks = {
    &TerminalCallbacks::damage,
    &TerminalCallbacks::moverect,
    &TerminalCallbacks::movecursor,
    &TerminalCallbacks::settermprop,
    &TerminalCallbacks::bell,
    &TerminalCallbacks::resize,
    &TerminalCallbacks::pushLine,
    &TerminalCallbacks::popLine,
    &TerminalCallbacks::clearScrollback,
};

} // namespace

TerminalWidget::TerminalWidget(QWidget *parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_InputMethodEnabled, true);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setAcceptDrops(true);
    setCursor(Qt::IBeamCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    m_font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    m_font.setFamilies(QStringList{QStringLiteral("Cascadia Mono"), QStringLiteral("Consolas"),
                                   QStringLiteral("Microsoft YaHei UI")});
    m_font.setStyleHint(QFont::Monospace);
    m_font.setPixelSize(13);

    updateMetrics();

    m_vterm = vterm_new(m_rows, m_cols);
    vterm_set_utf8(m_vterm, 1);
    m_screen = vterm_obtain_screen(m_vterm);
    vterm_screen_set_callbacks(m_screen, &kCallbacks, this);
    vterm_screen_set_damage_merge(m_screen, VTERM_DAMAGE_SCREEN);
    vterm_screen_enable_altscreen(m_screen, 1);
    vterm_screen_reset(m_screen, 1);

    // Use a muted One Dark-like ANSI palette instead of the saturated xterm
    // defaults; bright blue/green shell colors stay readable on the dark UI.
    if (VTermState *state = vterm_obtain_state(m_vterm)) {
        static const QColor palette[16] = {
            QColor(QStringLiteral("#0a0e13")), QColor(QStringLiteral("#e06c75")),
            QColor(QStringLiteral("#98c379")), QColor(QStringLiteral("#e5c07b")),
            QColor(QStringLiteral("#61afef")), QColor(QStringLiteral("#c678dd")),
            QColor(QStringLiteral("#56b6c2")), QColor(QStringLiteral("#abb2bf")),
            QColor(QStringLiteral("#5c6370")), QColor(QStringLiteral("#ff7b86")),
            QColor(QStringLiteral("#b5e890")), QColor(QStringLiteral("#ffd68a")),
            QColor(QStringLiteral("#82c0ff")), QColor(QStringLiteral("#d99cff")),
            QColor(QStringLiteral("#7fd6e0")), QColor(QStringLiteral("#e6edf3"))
        };
        for (int i = 0; i < 16; ++i) {
            VTermColor color;
            vterm_color_rgb(&color, uint8_t(palette[i].red()),
                            uint8_t(palette[i].green()), uint8_t(palette[i].blue()));
            vterm_state_set_palette_color(state, i, &color);
        }
        VTermColor fg;
        VTermColor bg;
        vterm_color_rgb(&fg, 0xd7, 0xe0, 0xdc);
        vterm_color_rgb(&bg, 0x0a, 0x0e, 0x13);
        vterm_state_set_default_colors(state, &fg, &bg);
    }

    m_repaintTimer = new QTimer(this);
    m_repaintTimer->setSingleShot(true);
    m_repaintTimer->setInterval(16);
    connect(m_repaintTimer, &QTimer::timeout, this, [this] {
        if (m_scrollBarDirty) {
            m_scrollBarDirty = false;
            updateScrollBar();
        }
        update();
    });

    m_blinkTimer = new QTimer(this);
    m_blinkTimer->setInterval(540);
    connect(m_blinkTimer, &QTimer::timeout, this, [this] {
        if (!m_focused)
            return;
        m_blinkOn = !m_blinkOn;
        update();
    });

    m_gridTimer = new QTimer(this);
    m_gridTimer->setSingleShot(true);
    m_gridTimer->setInterval(45);
    connect(m_gridTimer, &QTimer::timeout, this, &TerminalWidget::ensureGridSize);

    m_scrollBar = new QScrollBar(Qt::Vertical, this);
    m_scrollBar->setObjectName(QStringLiteral("TerminalScroll"));
    m_scrollBar->setSingleStep(1);
    m_scrollBar->setPageStep(m_rows);
    m_scrollBar->setVisible(false);
    m_scrollBar->raise();
    connect(m_scrollBar, &QScrollBar::valueChanged, this, [this](int value) {
        const int offset = m_history.size() - value;
        if (offset != m_scrollOffset) {
            m_scrollOffset = offset;
            clearSelection();
            update();
        }
    });
}

TerminalWidget::~TerminalWidget()
{
    if (m_vterm)
        vterm_free(m_vterm);
}

QSize TerminalWidget::sizeHint() const
{
    return QSize(m_cols * m_cellWidth + 2 * kMargin, m_rows * m_cellHeight + 2 * kMargin);
}

QSize TerminalWidget::minimumSizeHint() const
{
    return QSize(20 * m_cellWidth + 2 * kMargin, 5 * m_cellHeight + 2 * kMargin);
}

void TerminalWidget::updateMetrics()
{
    const QFontMetrics metrics(m_font);
    m_cellWidth = qMax(6, metrics.horizontalAdvance(QLatin1Char('M')));
    m_cellHeight = qMax(10, metrics.lineSpacing());
    m_ascent = metrics.ascent();
    updateGeometry();
}

void TerminalWidget::setFontPixelSize(int pixels)
{
    m_font.setPixelSize(qMax(8, pixels));
    updateMetrics();
    update();
}

void TerminalWidget::feed(const QByteArray &data)
{
    if (!m_vterm || data.isEmpty())
        return;
    vterm_input_write(m_vterm, data.constData(), size_t(data.size()));
    vterm_screen_flush_damage(m_screen);
    scheduleRepaint();
}

void TerminalWidget::clearView()
{
    if (!m_screen)
        return;
    vterm_screen_reset(m_screen, 1);
    m_title.clear();
    m_hasSelection = false;
    m_selecting = false;
    m_history.clear();
    m_scrollOffset = 0;
    updateScrollBar();
    scheduleRepaint();
}

void TerminalWidget::setFixedGrid(int cols, int rows)
{
    m_fixedGrid = true;
    m_cols = qMax(20, cols);
    m_rows = qMax(5, rows);
    clearSelection();
    if (m_vterm)
        vterm_set_size(m_vterm, m_rows, m_cols);
    updateScrollBar();
    updateGeometry();
    scheduleRepaint();
}

void TerminalWidget::setAutoGrid()
{
    m_fixedGrid = false;
    ensureGridSize();
}

void TerminalWidget::ensureGridSize()
{
    if (m_gridTimer)
        m_gridTimer->stop();
    if (m_fixedGrid || !m_vterm)
        return;

    const int cols = qMax(20, (width() - 2 * kMargin - 12) / m_cellWidth);
    const int rows = qMax(5, (height() - 2 * kMargin) / m_cellHeight);
    if (cols == m_cols && rows == m_rows)
        return;

    m_cols = cols;
    m_rows = rows;
    clearSelection();
    vterm_set_size(m_vterm, m_rows, m_cols);
    updateScrollBar();
    emit gridResized(m_cols, m_rows);
    scheduleRepaint();
}

void TerminalWidget::scheduleRepaint()
{
    if (m_repaintTimer && !m_repaintTimer->isActive())
        m_repaintTimer->start();
}

void TerminalWidget::updateCursor(int row, int col, int visible)
{
    m_cursorRow = row;
    m_cursorCol = col;
    m_cursorVisible = visible != 0;
    scheduleRepaint();
}

void TerminalWidget::updateTitleFragment(const QByteArray &fragment, bool initial, bool final)
{
    if (initial)
        m_title.clear();
    m_title.append(fragment);
    if (final && !m_title.isEmpty())
        emit titleChanged(QString::fromUtf8(m_title));
}

void TerminalWidget::paintEvent(QPaintEvent *event)
{
    AnimProbe::mark("terminal-paint");
    Q_UNUSED(event);

    QPainter painter(this);
    painter.fillRect(rect(), kDefaultBg);
    if (!m_screen)
        return;

    painter.setFont(m_font);
    int currentFontStyle = 0;

    auto paintCell = [&](int row, int col, const VTermScreenCell &cell, bool selected) {
        // libvterm marks the continuation cell of a wide character with an
        // invalid codepoint (0xFFFFFFFF) while keeping width == 1.
        if (cell.width == 0 || cell.chars[0] > 0x10FFFFu)
            return;

        const int cellWidth = cell.width > 0 ? cell.width : 1;
        QColor fg = convertColor(m_screen, cell.fg, kDefaultFg, false);
        QColor bg = convertColor(m_screen, cell.bg, kDefaultBg, true);

        if (cell.attrs.reverse)
            std::swap(fg, bg);
        if (cell.attrs.conceal)
            fg = bg;

        const int y = kMargin + row * m_cellHeight;
        const int x = kMargin + col * m_cellWidth;
        const QRectF rect(x, y, cellWidth * m_cellWidth, m_cellHeight);
        if (bg != kDefaultBg)
            painter.fillRect(rect, bg);
        if (selected)
            painter.fillRect(rect, QColor(138, 180, 248, 72));

        // Most terminal cells are blank; avoid constructing a QString for them.
        if (cell.chars[0] != 0 && cell.chars[0] != 0x20u) {
            QString text;
            for (int i = 0; i < VTERM_MAX_CHARS_PER_CELL && cell.chars[i] != 0; ++i)
                text.append(QString::fromUcs4(&cell.chars[i], 1));
            if (!text.isEmpty()) {
                const int style = (cell.attrs.bold ? 1 : 0)
                                  | (cell.attrs.italic ? 2 : 0);
                if (style != currentFontStyle) {
                    QFont font = m_font;
                    font.setBold(style & 1);
                    font.setItalic(style & 2);
                    painter.setFont(font);
                    currentFontStyle = style;
                }
                painter.setPen(fg);
                painter.drawText(QPointF(x, y + m_ascent), text);
            }
        }

        painter.setPen(fg);
        if (cell.attrs.underline != VTERM_UNDERLINE_OFF) {
            painter.drawLine(QPointF(x, y + m_ascent + 2),
                             QPointF(x + cellWidth * m_cellWidth, y + m_ascent + 2));
        }
        if (cell.attrs.strike) {
            const qreal middle = y + m_cellHeight / 2.0;
            painter.drawLine(QPointF(x, middle),
                             QPointF(x + cellWidth * m_cellWidth, middle));
        }
    };

    const int totalLines = m_history.size() + m_rows;
    const int topLine = totalLines - m_rows - m_scrollOffset;

    for (int row = 0; row < m_rows; ++row) {
        const int line = topLine + row;
        if (line < 0)
            continue;

        if (line < m_history.size()) {
            const QVector<VTermScreenCell> &cells = m_history.at(line);
            const int columns = qMin(m_cols, cells.size());
            for (int col = 0; col < columns; ++col)
                paintCell(row, col, cells.at(col), cellSelected(line, col));
            continue;
        }

        const int screenRow = line - m_history.size();
        if (screenRow < 0 || screenRow >= m_rows)
            continue;

        for (int col = 0; col < m_cols; ++col) {
            VTermScreenCell cell;
            if (!vterm_screen_get_cell(m_screen, VTermPos{screenRow, col}, &cell))
                continue;
            paintCell(row, col, cell, cellSelected(line, col));
        }
    }

    if (m_scrollOffset == 0 && m_focused && m_cursorVisible && m_blinkOn
        && m_cursorRow >= 0 && m_cursorRow < m_rows && m_cursorCol >= 0
        && m_cursorCol < m_cols) {
        const QRectF cursorRect(kMargin + m_cursorCol * m_cellWidth,
                                kMargin + m_cursorRow * m_cellHeight, m_cellWidth,
                                m_cellHeight);
        painter.fillRect(cursorRect, QColor(138, 180, 248, 55));
        painter.setPen(QPen(QColor(138, 180, 248, 190), 1));
        painter.drawRect(cursorRect.adjusted(0.5, 0.5, -0.5, -0.5));
    }

    if (m_dropActive) {
        painter.setBrush(QColor(138, 180, 248, 16));
        painter.setPen(QPen(QColor(138, 180, 248, 190), 1.5, Qt::DashLine));
        painter.drawRoundedRect(rect().adjusted(2, 2, -2, -2), 8, 8);

        QFont hintFont = m_font;
        hintFont.setPixelSize(12);
        hintFont.setBold(true);
        painter.setFont(hintFont);
        painter.setPen(QColor(200, 245, 228));
        painter.drawText(rect().adjusted(0, 0, 0, -12), Qt::AlignHCenter | Qt::AlignBottom,
                         m_pathDropsEnabled ? QStringLiteral("松开以插入路径")
                                            : QStringLiteral("松开以插入内容"));
    }
}

void TerminalWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_scrollBar) {
        m_scrollBar->setGeometry(width() - 11, kMargin, 10,
                                 qMax(0, height() - 2 * kMargin));
        m_scrollBar->raise();
    }
    if (!m_fixedGrid && m_gridTimer)
        m_gridTimer->start();
    else
        ensureGridSize();
    updateScrollBar();
}

bool TerminalWidget::focusNextPrevChild(bool next)
{
    Q_UNUSED(next);
    // Tab is a terminal input character, never a focus-navigation key.
    return false;
}

void TerminalWidget::keyPressEvent(QKeyEvent *event)
{
    const Qt::KeyboardModifiers modifiers = event->modifiers();
    const bool control = modifiers.testFlag(Qt::ControlModifier);
    const bool alt = modifiers.testFlag(Qt::AltModifier);
    const bool shift = modifiers.testFlag(Qt::ShiftModifier);
    const int key = event->key();

    if (control && key == Qt::Key_L)
        clearHistory();

    if (shift && (key == Qt::Key_PageUp || key == Qt::Key_PageDown)) {
        const int page = qMax(1, m_rows - 1);
        setScrollOffset(m_scrollOffset + (key == Qt::Key_PageUp ? page : -page));
        event->accept();
        return;
    }

    if (control && key == Qt::Key_C) {
        if (m_hasSelection) {
            copySelection();
            event->accept();
            return;
        }
        if (shift) {
            event->accept();
            return;
        }
    }

    if ((control && shift && key == Qt::Key_V) || (shift && key == Qt::Key_Insert)) {
        const QByteArray text = QApplication::clipboard()->text().toUtf8();
        if (!text.isEmpty())
            emit input(text);
        return;
    }

    if (m_hasSelection)
        clearSelection();

    QByteArray bytes;

    if (control) {
        if (key >= Qt::Key_A && key <= Qt::Key_Z) {
            bytes.append(static_cast<char>(key - Qt::Key_A + 1));
        } else if (key == Qt::Key_Space) {
            bytes.append('\0');
        } else if (key == Qt::Key_BracketLeft) {
            bytes.append(0x1b);
        } else if (key == Qt::Key_Backslash) {
            bytes.append(0x1c);
        } else if (key == Qt::Key_BracketRight) {
            bytes.append(0x1d);
        }
    }

    if (bytes.isEmpty()) {
        switch (key) {
        case Qt::Key_Return:
        case Qt::Key_Enter:
            bytes = "\r";
            break;
        case Qt::Key_Backspace:
            bytes = "\x7f";
            break;
        case Qt::Key_Tab:
            bytes = shift ? QByteArray("\x1b[Z") : QByteArray("\t");
            break;
        case Qt::Key_Backtab:
            bytes = "\x1b[Z";
            break;
        case Qt::Key_Escape:
            bytes = "\x1b";
            break;
        case Qt::Key_Up:
            bytes = "\x1b[A";
            break;
        case Qt::Key_Down:
            bytes = "\x1b[B";
            break;
        case Qt::Key_Right:
            bytes = "\x1b[C";
            break;
        case Qt::Key_Left:
            bytes = "\x1b[D";
            break;
        case Qt::Key_Home:
            bytes = "\x1b[H";
            break;
        case Qt::Key_End:
            bytes = "\x1b[F";
            break;
        case Qt::Key_Insert:
            bytes = "\x1b[2~";
            break;
        case Qt::Key_Delete:
            bytes = "\x1b[3~";
            break;
        case Qt::Key_PageUp:
            bytes = "\x1b[5~";
            break;
        case Qt::Key_PageDown:
            bytes = "\x1b[6~";
            break;
        case Qt::Key_F1:
            bytes = "\x1bOP";
            break;
        case Qt::Key_F2:
            bytes = "\x1bOQ";
            break;
        case Qt::Key_F3:
            bytes = "\x1bOR";
            break;
        case Qt::Key_F4:
            bytes = "\x1bOS";
            break;
        case Qt::Key_F5:
            bytes = "\x1b[15~";
            break;
        case Qt::Key_F6:
            bytes = "\x1b[17~";
            break;
        case Qt::Key_F7:
            bytes = "\x1b[18~";
            break;
        case Qt::Key_F8:
            bytes = "\x1b[19~";
            break;
        case Qt::Key_F9:
            bytes = "\x1b[20~";
            break;
        case Qt::Key_F10:
            bytes = "\x1b[21~";
            break;
        case Qt::Key_F11:
            bytes = "\x1b[23~";
            break;
        case Qt::Key_F12:
            bytes = "\x1b[24~";
            break;
        default:
            if (!event->text().isEmpty())
                bytes = event->text().toUtf8();
            break;
        }
    }

    if (alt && !bytes.isEmpty())
        bytes.prepend('\x1b');

    if (!bytes.isEmpty()) {
        emit input(bytes);
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void TerminalWidget::focusInEvent(QFocusEvent *event)
{
    m_focused = true;
    m_blinkOn = true;
    if (m_blinkTimer)
        m_blinkTimer->start();
    update();
    QWidget::focusInEvent(event);
}

void TerminalWidget::focusOutEvent(QFocusEvent *event)
{
    m_focused = false;
    if (m_blinkTimer)
        m_blinkTimer->stop();
    update();
    QWidget::focusOutEvent(event);
}

void TerminalWidget::inputMethodEvent(QInputMethodEvent *event)
{
    if (!event->commitString().isEmpty())
        emit input(event->commitString().toUtf8());
    event->accept();
}

QVariant TerminalWidget::inputMethodQuery(Qt::InputMethodQuery query) const
{
    if (query == Qt::ImEnabled)
        return true;
    if (query == Qt::ImCursorRectangle) {
        return QRect(kMargin + m_cursorCol * m_cellWidth,
                     kMargin + m_cursorRow * m_cellHeight, m_cellWidth, m_cellHeight);
    }
    return QWidget::inputMethodQuery(query);
}

void TerminalWidget::mousePressEvent(QMouseEvent *event)
{
    setFocus(Qt::MouseFocusReason);

    if (event->button() == Qt::RightButton) {
        const QString text = QApplication::clipboard()->text();
        if (!text.isEmpty()) {
            clearSelection();
            emit input(text.toUtf8());
        }
        event->accept();
        return;
    }

    if (event->button() == Qt::LeftButton) {
        m_selecting = true;
        m_selAnchor = cellAt(event->position());
        m_selCursor = m_selAnchor;
        m_hasSelection = false;
        update();
        event->accept();
        return;
    }

    QWidget::mousePressEvent(event);
}

void TerminalWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_selecting && (event->buttons() & Qt::LeftButton)) {
        const QPoint cell = cellAt(event->position());
        if (cell != m_selCursor) {
            m_selCursor = cell;
            m_hasSelection = true;
            update();
        }
        event->accept();
        return;
    }

    QWidget::mouseMoveEvent(event);
}

void TerminalWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_selecting) {
        m_selecting = false;
        if (m_hasSelection)
            copySelection();
        event->accept();
        return;
    }

    QWidget::mouseReleaseEvent(event);
}

void TerminalWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mouseDoubleClickEvent(event);
        return;
    }

    const QPoint cell = cellAt(event->position());
    const auto blankAt = [this](int line, int col) {
        VTermScreenCell cell;
        if (!cellAt(line, col, cell))
            return true;
        return cellText(cell).trimmed().isEmpty();
    };

    m_selecting = false;
    if (blankAt(cell.y(), cell.x())) {
        clearSelection();
        return;
    }

    int first = cell.x();
    int last = cell.x();
    while (first > 0 && !blankAt(cell.y(), first - 1))
        --first;
    while (last < m_cols - 1 && !blankAt(cell.y(), last + 1))
        ++last;

    m_selAnchor = QPoint(first, cell.y());
    m_selCursor = QPoint(last, cell.y());
    m_hasSelection = true;
    update();
    copySelection();
    event->accept();
}

void TerminalWidget::wheelEvent(QWheelEvent *event)
{
    if (m_history.isEmpty() || event->angleDelta().y() == 0) {
        QWidget::wheelEvent(event);
        return;
    }

    const int steps = event->angleDelta().y() / 120;
    if (steps == 0) {
        QWidget::wheelEvent(event);
        return;
    }

    const int lines = qMax(1, QApplication::wheelScrollLines());
    setScrollOffset(m_scrollOffset + steps * lines);
    event->accept();
}

int TerminalWidget::topLine() const
{
    return m_history.size() - m_scrollOffset;
}

QPoint TerminalWidget::cellAt(const QPointF &pos) const
{
    const int col = qBound(0, int((pos.x() - kMargin) / m_cellWidth), m_cols - 1);
    const int row = qBound(0, int((pos.y() - kMargin) / m_cellHeight), m_rows - 1);
    return QPoint(col, topLine() + row);
}

bool TerminalWidget::cellAt(int line, int col, VTermScreenCell &cell) const
{
    if (!m_screen || line < 0 || col < 0 || col >= m_cols)
        return false;

    if (line < m_history.size()) {
        const QVector<VTermScreenCell> &cells = m_history.at(line);
        if (col >= cells.size())
            return false;
        cell = cells.at(col);
        return true;
    }

    const int screenRow = line - m_history.size();
    if (screenRow < 0 || screenRow >= m_rows)
        return false;
    return vterm_screen_get_cell(m_screen, VTermPos{screenRow, col}, &cell);
}

bool TerminalWidget::cellSelected(int line, int col) const
{
    if (!m_hasSelection)
        return false;

    QPoint first = m_selAnchor;
    QPoint last = m_selCursor;
    if (posBefore(last, first))
        std::swap(first, last);

    const QPoint cell(col, line);
    return !posBefore(cell, first) && !posBefore(last, cell);
}

int TerminalWidget::selectedRowEnd(int line) const
{
    if (!m_hasSelection)
        return -1;

    QPoint first = m_selAnchor;
    QPoint last = m_selCursor;
    if (posBefore(last, first))
        std::swap(first, last);

    first.setX(qBound(0, first.x(), m_cols - 1));
    last.setX(qBound(0, last.x(), m_cols - 1));

    if (line < first.y() || line > last.y())
        return -1;

    const int startCol = line == first.y() ? first.x() : 0;
    const int endCol = line == last.y() ? last.x() : m_cols - 1;
    for (int col = endCol; col >= startCol; --col) {
        VTermScreenCell cell;
        if (!cellAt(line, col, cell))
            continue;
        if (!cellText(cell).trimmed().isEmpty())
            return col;
    }
    return -1;
}

QString TerminalWidget::selectionText() const
{
    if (!m_hasSelection)
        return {};

    QPoint first = m_selAnchor;
    QPoint last = m_selCursor;
    if (posBefore(last, first))
        std::swap(first, last);

    first.setX(qBound(0, first.x(), m_cols - 1));
    last.setX(qBound(0, last.x(), m_cols - 1));
    first.setY(qBound(0, first.y(), m_history.size() + m_rows - 1));
    last.setY(qBound(0, last.y(), m_history.size() + m_rows - 1));

    QStringList lines;
    for (int line = first.y(); line <= last.y(); ++line) {
        const int contentEnd = selectedRowEnd(line);
        if (contentEnd < 0) {
            lines.append(QString());
            continue;
        }

        const int startCol = line == first.y() ? first.x() : 0;
        const int endCol = qMin(contentEnd, line == last.y() ? last.x() : m_cols - 1);
        if (endCol < startCol) {
            lines.append(QString());
            continue;
        }

        QString text;
        for (int col = startCol; col <= endCol;) {
            VTermScreenCell cell;
            if (!cellAt(line, col, cell))
                break;
            if (cell.width > 0) {
                if (cell.chars[0] == 0)
                    text.append(QLatin1Char(' '));
                else
                    text.append(cellText(cell));
            }
            col += qMax(1, int(cell.width));
        }
        while (text.endsWith(QLatin1Char(' ')))
            text.chop(1);
        lines.append(text);
    }

    while (!lines.isEmpty() && lines.first().trimmed().isEmpty())
        lines.removeFirst();
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
        lines.removeLast();

    return lines.join(QLatin1Char('\n'));
}

bool TerminalWidget::copySelection()
{
    const QString text = selectionText();
    if (text.trimmed().isEmpty())
        return false;
    QApplication::clipboard()->setText(text, QClipboard::Clipboard);
    return true;
}

void TerminalWidget::clearSelection()
{
    if (!m_hasSelection && !m_selecting)
        return;
    m_hasSelection = false;
    m_selecting = false;
    update();
}

void TerminalWidget::pushHistoryLine(int cols, const VTermScreenCell *cells)
{
    if (!cells || cols <= 0)
        return;

    QVector<VTermScreenCell> line(cols);
    for (int i = 0; i < cols; ++i)
        line[i] = cells[i];
    m_history.append(std::move(line));

    if (m_scrollOffset > 0)
        ++m_scrollOffset;
    while (m_history.size() > kMaxHistoryLines) {
        m_history.removeFirst();
        if (m_scrollOffset > 0)
            --m_scrollOffset;
        if (m_hasSelection || m_selecting) {
            if (m_selAnchor.y() <= 0 || m_selCursor.y() <= 0) {
                clearSelection();
            } else {
                m_selAnchor.setY(m_selAnchor.y() - 1);
                m_selCursor.setY(m_selCursor.y() - 1);
            }
        }
    }
    m_scrollBarDirty = true;
    scheduleRepaint();
}

int TerminalWidget::popHistoryLine(int cols, VTermScreenCell *cells)
{
    if (m_history.isEmpty() || !cells || cols <= 0)
        return 0;

    const QVector<VTermScreenCell> line = m_history.takeLast();
    for (int i = 0; i < cols; ++i)
        cells[i] = i < line.size() ? line[i] : VTermScreenCell{};
    if (m_scrollOffset > 0)
        --m_scrollOffset;
    m_scrollBarDirty = true;
    scheduleRepaint();
    return 1;
}

void TerminalWidget::clearHistory()
{
    clearSelection();
    m_history.clear();
    m_scrollOffset = 0;
    updateScrollBar();
    update();
}

void TerminalWidget::updateScrollBar()
{
    if (!m_scrollBar)
        return;

    m_scrollOffset = qBound(0, m_scrollOffset, m_history.size());
    QSignalBlocker blocker(m_scrollBar);
    m_scrollBar->setPageStep(qMax(1, m_rows));
    m_scrollBar->setRange(0, m_history.size());
    m_scrollBar->setValue(m_history.size() - m_scrollOffset);
    m_scrollBar->setVisible(!m_history.isEmpty());
}

void TerminalWidget::setScrollOffset(int offset)
{
    offset = qBound(0, offset, m_history.size());
    if (offset == m_scrollOffset)
        return;

    m_scrollOffset = offset;
    m_hasSelection = false;
    m_selecting = false;
    if (m_scrollBar) {
        QSignalBlocker blocker(m_scrollBar);
        m_scrollBar->setValue(m_history.size() - m_scrollOffset);
    }
    update();
}

QString TerminalWidget::quotedPath(const QString &path) const
{
    if (m_quoteStyle == QuoteStyle::Posix) {
        QString escaped = path;
        escaped.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
        return QLatin1Char('\'') + escaped + QLatin1Char('\'');
    }
    return QLatin1Char('"') + path + QLatin1Char('"');
}

void TerminalWidget::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls() && !m_pathDropsEnabled) {
        event->ignore();
        return;
    }
    if (!event->mimeData()->hasUrls() && !event->mimeData()->hasText()) {
        event->ignore();
        return;
    }
    m_dropActive = true;
    update();
    event->acceptProposedAction();
}

void TerminalWidget::dragMoveEvent(QDragMoveEvent *event)
{
    if (m_dropActive)
        event->acceptProposedAction();
    else
        event->ignore();
}

void TerminalWidget::dragLeaveEvent(QDragLeaveEvent *event)
{
    Q_UNUSED(event);
    m_dropActive = false;
    update();
}

void TerminalWidget::dropEvent(QDropEvent *event)
{
    m_dropActive = false;
    update();

    QStringList pieces;
    if (m_pathDropsEnabled) {
        for (const QUrl &url : event->mimeData()->urls()) {
            if (url.isLocalFile())
                pieces.append(quotedPath(QDir::toNativeSeparators(url.toLocalFile())));
        }
    }

    if (!pieces.isEmpty()) {
        const QByteArray data = (pieces.join(QLatin1Char(' ')) + QLatin1Char(' ')).toUtf8();
        emit input(data);
    } else if (event->mimeData()->hasText()) {
        const QString text = event->mimeData()->text();
        if (!text.isEmpty())
            emit input(text.toUtf8());
    }

    event->acceptProposedAction();
    setFocus(Qt::MouseFocusReason);
}
