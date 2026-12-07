#pragma once

#include <QWidget>
#include <QFont>
#include <QByteArray>
#include <QPoint>
#include <QString>
#include <QVector>

#include <vterm.h>

class QScrollBar;
class QTimer;
class QWheelEvent;

struct TerminalCallbacks;

class TerminalWidget : public QWidget {
    Q_OBJECT
public:
    enum class QuoteStyle {
        Windows,
        Posix,
    };

    explicit TerminalWidget(QWidget *parent = nullptr);
    ~TerminalWidget() override;

    void feed(const QByteArray &data);
    void clearView();
    void setFixedGrid(int cols, int rows);
    void setAutoGrid();
    void setFontPixelSize(int pixels);
    void setQuoteStyle(QuoteStyle style) { m_quoteStyle = style; }
    void setPathDropsEnabled(bool enabled) { m_pathDropsEnabled = enabled; }

    int columns() const { return m_cols; }
    int rows() const { return m_rows; }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void input(const QByteArray &data);
    void gridResized(int cols, int rows);
    void titleChanged(const QString &title);
    void bell();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void inputMethodEvent(QInputMethodEvent *event) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;
    bool focusNextPrevChild(bool next) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    friend struct TerminalCallbacks;

    void scheduleRepaint();
    void updateCursor(int row, int col, int visible);
    void updateTitleFragment(const QByteArray &fragment, bool initial, bool final);
    void updateMetrics();
    void ensureGridSize();
    QString quotedPath(const QString &path) const;

    int topLine() const;
    QPoint cellAt(const QPointF &pos) const;
    bool cellAt(int line, int col, VTermScreenCell &cell) const;
    bool cellSelected(int line, int col) const;
    int selectedRowEnd(int line) const;
    QString selectionText() const;
    bool copySelection();
    void clearSelection();

    void pushHistoryLine(int cols, const VTermScreenCell *cells);
    int popHistoryLine(int cols, VTermScreenCell *cells);
    void clearHistory();
    void updateScrollBar();
    void setScrollOffset(int offset);

    VTerm *m_vterm = nullptr;
    VTermScreen *m_screen = nullptr;
    int m_cols = 80;
    int m_rows = 24;
    bool m_fixedGrid = false;

    QFont m_font;
    int m_cellWidth = 8;
    int m_cellHeight = 16;
    int m_ascent = 12;

    int m_cursorRow = 0;
    int m_cursorCol = 0;
    bool m_cursorVisible = true;
    bool m_focused = false;
    bool m_blinkOn = true;

    QTimer *m_repaintTimer = nullptr;
    QTimer *m_blinkTimer = nullptr;
    QTimer *m_gridTimer = nullptr;
    QByteArray m_title;
    QuoteStyle m_quoteStyle = QuoteStyle::Windows;
    bool m_pathDropsEnabled = true;
    bool m_dropActive = false;

    bool m_selecting = false;
    bool m_hasSelection = false;
    QPoint m_selAnchor;
    QPoint m_selCursor;

    QScrollBar *m_scrollBar = nullptr;
    QVector<QVector<VTermScreenCell>> m_history;
    int m_scrollOffset = 0;
    bool m_scrollBarDirty = false;
};
