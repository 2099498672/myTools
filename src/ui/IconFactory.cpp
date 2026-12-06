#include "ui/IconFactory.h"

#include <QGuiApplication>
#include <QFont>
#include <QFontDatabase>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QSvgRenderer>
#include <QTransform>

namespace {

#define SVG(body) QString::fromUtf8( \
    "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\" fill=\"none\" " \
    "stroke=\"currentColor\" stroke-width=\"1.6\" stroke-linecap=\"round\" " \
    "stroke-linejoin=\"round\">" body "</svg>")

const QHash<QString, QString> &icons()
{
    static const QHash<QString, QString> map = {
        {QStringLiteral("grid"),
         SVG("<rect x=\"3\" y=\"3\" width=\"7\" height=\"7\" rx=\"1.5\"/>"
             "<rect x=\"14\" y=\"3\" width=\"7\" height=\"7\" rx=\"1.5\"/>"
             "<rect x=\"3\" y=\"14\" width=\"7\" height=\"7\" rx=\"1.5\"/>"
             "<rect x=\"14\" y=\"14\" width=\"7\" height=\"7\" rx=\"1.5\"/>")},
        {QStringLiteral("home"),
         SVG("<path d=\"M3 11l9-8 9 8\"/><path d=\"M5 10v10h5v-6h4v6h5V10\"/>")},
        {QStringLiteral("folder"),
         SVG("<path d=\"M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z\"/>")},
        {QStringLiteral("folder-open"),
         SVG("<path d=\"M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v1\"/>"
             "<path d=\"M3 9h18l-2 10a1 1 0 0 1-1 1H6a1 1 0 0 1-1-1z\"/>")},
        {QStringLiteral("terminal"),
         SVG("<rect x=\"3.5\" y=\"4.5\" width=\"17\" height=\"15\" rx=\"2.2\"/>"
             "<path d=\"M7.5 10l3 2.5-3 2.5\"/><path d=\"M12.5 15h4\"/>")},
        {QStringLiteral("monitor"),
         SVG("<rect x=\"2\" y=\"4\" width=\"20\" height=\"13\" rx=\"2\"/>"
             "<path d=\"M8 21h8M12 17v4\"/><path d=\"M7 9l2 2-2 2M12 13h4\"/>")},
        {QStringLiteral("usb"),
         SVG("<path d=\"M8.5 9.2V4.2M15.5 9.2V4.2\"/>"
             "<path d=\"M5.8 9.2h12.4v2.6a6.2 6.2 0 0 1-12.4 0z\"/>"
             "<path d=\"M12 18v2.6\"/>")},
        {QStringLiteral("globe"),
         SVG("<circle cx=\"12\" cy=\"12\" r=\"9\"/><path d=\"M3 12h18\"/>"
             "<path d=\"M12 3c2.5 2.6 3.8 5.7 3.8 9S14.5 18.4 12 21c-2.5-2.6-3.8-5.7-3.8-9S9.5 5.6 12 3z\"/>")},
        {QStringLiteral("calculator"),
         SVG("<rect x=\"4\" y=\"2\" width=\"16\" height=\"20\" rx=\"2\"/>"
             "<path d=\"M8 6h8\"/>"
             "<path d=\"M8 11h.01M12 11h.01M16 11h.01M8 15h.01M12 15h.01M16 15h.01"
             "M8 19h.01M12 19h.01M16 19h.01\"/>")},
        {QStringLiteral("sliders"),
         SVG("<path d=\"M4 6h16M4 12h16M4 18h16\"/><circle cx=\"9\" cy=\"6\" r=\"2\"/>"
             "<circle cx=\"15\" cy=\"12\" r=\"2\"/><circle cx=\"7\" cy=\"18\" r=\"2\"/>")},
        {QStringLiteral("command"),
         SVG("<path d=\"M9 6a3 3 0 1 0-3 3h12a3 3 0 1 0-3-3v12a3 3 0 1 0 3-3H6a3 3 0 1 0 3 3z\"/>")},
        {QStringLiteral("search"),
         SVG("<circle cx=\"11\" cy=\"11\" r=\"7\"/><path d=\"M21 21l-4.3-4.3\"/>")},
        {QStringLiteral("help"),
         SVG("<circle cx=\"12\" cy=\"12\" r=\"9\"/>"
             "<path d=\"M9.5 9a2.5 2.5 0 1 1 4.2 1.8c-.8.6-1.7 1.1-1.7 2.2\"/>"
             "<path d=\"M12 17h.01\"/>")},
        {QStringLiteral("zoom-in"),
         SVG("<circle cx=\"11\" cy=\"11\" r=\"7\"/><path d=\"M21 21l-4.3-4.3\"/>"
             "<path d=\"M11 8v6M8 11h6\"/>")},
        {QStringLiteral("zoom-out"),
         SVG("<circle cx=\"11\" cy=\"11\" r=\"7\"/><path d=\"M21 21l-4.3-4.3\"/>"
             "<path d=\"M8 11h6\"/>")},
        {QStringLiteral("download"),
         SVG("<path d=\"M12 3v12\"/><path d=\"M7 10l5 5 5-5\"/>"
             "<path d=\"M4 19v1a1 1 0 0 0 1 1h14a1 1 0 0 0 1-1v-1\"/>")},
        {QStringLiteral("plus"),
         SVG("<path d=\"M12 5v14M5 12h14\"/>")},
        {QStringLiteral("close"),
         SVG("<path d=\"M6 6l12 12M18 6L6 18\"/>")},
        {QStringLiteral("more"),
         SVG("<circle cx=\"5\" cy=\"12\" r=\"1\"/><circle cx=\"12\" cy=\"12\" r=\"1\"/>"
             "<circle cx=\"19\" cy=\"12\" r=\"1\"/>")},
        {QStringLiteral("menu"),
         SVG("<path d=\"M4 6h16M4 12h16M4 18h16\"/>")},
        {QStringLiteral("list"),
         SVG("<path d=\"M9 6h12M9 12h12M9 18h12\"/><circle cx=\"4.5\" cy=\"6\" r=\"1\"/>"
             "<circle cx=\"4.5\" cy=\"12\" r=\"1\"/><circle cx=\"4.5\" cy=\"18\" r=\"1\"/>")},
        {QStringLiteral("split-h"),
         SVG("<rect x=\"3\" y=\"5\" width=\"18\" height=\"14\" rx=\"2\"/><path d=\"M12 5v14\"/>")},
        {QStringLiteral("split-v"),
         SVG("<rect x=\"3\" y=\"5\" width=\"18\" height=\"14\" rx=\"2\"/><path d=\"M3 12h18\"/>")},
        {QStringLiteral("archive"),
         SVG("<rect x=\"3\" y=\"4\" width=\"18\" height=\"5\" rx=\"1\"/>"
             "<path d=\"M5 9v10a1 1 0 0 0 1 1h12a1 1 0 0 0 1-1V9\"/><path d=\"M10 13h4\"/>")},
        {QStringLiteral("clock"),
         SVG("<circle cx=\"12\" cy=\"12\" r=\"9\"/><path d=\"M12 7v5l3 2\"/>")},
        {QStringLiteral("pause"),
         SVG("<rect x=\"7\" y=\"5\" width=\"3\" height=\"14\" rx=\"1\"/>"
             "<rect x=\"14\" y=\"5\" width=\"3\" height=\"14\" rx=\"1\"/>")},
        {QStringLiteral("trash"),
         SVG("<path d=\"M4 7h16M9 7V5a1 1 0 0 1 1-1h4a1 1 0 0 1 1 1v2\"/>"
             "<path d=\"M6 7l1 13a1 1 0 0 0 1 1h8a1 1 0 0 0 1-1l1-13\"/>")},
        {QStringLiteral("save"),
         SVG("<path d=\"M19 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h11l5 5v11a2 2 0 0 1-2 2z\"/>"
             "<path d=\"M17 21v-8H7v8M7 3v5h8\"/>")},
        {QStringLiteral("send"),
         SVG("<path d=\"M22 2L11 13\"/><path d=\"M22 2l-7 20-4-9-9-4z\"/>")},
        {QStringLiteral("branch"),
         SVG("<circle cx=\"6\" cy=\"4\" r=\"2\"/><circle cx=\"6\" cy=\"20\" r=\"2\"/>"
             "<circle cx=\"18\" cy=\"6\" r=\"2\"/><path d=\"M6 6v12\"/><path d=\"M18 8c0 4-3 4-6 5\"/>")},
        {QStringLiteral("bell"),
         SVG("<path d=\"M18 8a6 6 0 1 0-12 0c0 7-3 7-3 7h18s-3 0-3-7\"/>"
             "<path d=\"M10 21a2 2 0 0 0 4 0\"/>")},
        {QStringLiteral("link"),
         SVG("<path d=\"M10 13a5 5 0 0 0 7 0l2-2a5 5 0 0 0-7-7l-1 1\"/>"
             "<path d=\"M14 11a5 5 0 0 0-7 0l-2 2a5 5 0 0 0 7 7l1-1\"/>")},
        {QStringLiteral("min"),
         SVG("<path d=\"M5 12h14\"/>")},
        {QStringLiteral("max"),
         SVG("<rect x=\"5\" y=\"5\" width=\"14\" height=\"14\" rx=\"1\"/>")},
        {QStringLiteral("restore"),
         SVG("<rect x=\"8\" y=\"8\" width=\"11\" height=\"11\" rx=\"1\"/>"
             "<path d=\"M5 16V5h11\"/>")},
        {QStringLiteral("check"),
         SVG("<path d=\"M4 12l5 5L20 6\"/>")},
        {QStringLiteral("code"),
         SVG("<path d=\"M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z\"/>"
             "<path d=\"M14 3v5h5\"/><path d=\"M10 12l-2 2 2 2M14 12l2 2-2 2\"/>")},
        {QStringLiteral("braces"),
         SVG("<path d=\"M9 4c-2 0-3 1-3 3v2c0 1-1 2-2 2 1 0 2 1 2 2v2c0 2 1 3 3 3\"/>"
             "<path d=\"M15 4c2 0 3 1 3 3v2c0 1 1 2 2 2-1 0-2 1-2 2v2c0 2-1 3-3 3\"/>")},
        {QStringLiteral("hash"),
         SVG("<path d=\"M4 9h16M4 15h16M10 3L8 21M16 3l-2 18\"/>")},
        {QStringLiteral("refresh"),
         SVG("<path d=\"M20 11a8 8 0 1 0-2.3 5.7\"/><path d=\"M20 4v7h-7\"/>")},
        {QStringLiteral("arrow-left"),
         SVG("<path d=\"M19 12H5M12 19l-7-7 7-7\"/>")},
        {QStringLiteral("arrow-right"),
         SVG("<path d=\"M5 12h14M12 5l7 7-7 7\"/>")},
        {QStringLiteral("arrow-up"),
         SVG("<path d=\"M12 19V5M5 12l7-7 7 7\"/>")},
        {QStringLiteral("chevron-down"),
         SVG("<path d=\"M6 9l6 6 6-6\"/>")},
        {QStringLiteral("chevron-right"),
         SVG("<path d=\"M9 6l6 6-6 6\"/>")},
        {QStringLiteral("lock"),
         SVG("<rect x=\"4\" y=\"11\" width=\"16\" height=\"10\" rx=\"2\"/>"
             "<path d=\"M8 11V7a4 4 0 0 1 8 0v4\"/>")},
        {QStringLiteral("star"),
         SVG("<path d=\"M12 3l2.7 5.5 6.1.9-4.4 4.3 1 6.1-5.4-2.9-5.4 2.9 1-6.1L3.2 9.4l6.1-.9z\"/>")},
        {QStringLiteral("star-filled"),
         SVG("<path d=\"M12 3l2.7 5.5 6.1.9-4.4 4.3 1 6.1-5.4-2.9-5.4 2.9 1-6.1L3.2 9.4l6.1-.9z\" fill=\"currentColor\"/>")},
        {QStringLiteral("bookmarks"),
         SVG("<path d=\"M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z\"/>"
             "<path d=\"M12 11l1.2 2.5 2.8.4-2 2 .5 2.8-2.5-1.3-2.5 1.3.5-2.8-2-2 2.8-.4z\"/>")},
        {QStringLiteral("favorites"),
         SVG("<path d=\"M7.3 5.8l1.73 4.41 4.74.29-3.67 3.01 1.2 4.59-4-2.55-4 2.55 1.2-4.59-3.67-3.01 4.74-.29z\"/>"
             "<path d=\"M15.3 7.2h6.9M15.3 12h6.9M15.3 16.8h6.9\"/>")},
        {QStringLiteral("file"),
         SVG("<path d=\"M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z\"/>"
             "<path d=\"M14 3v5h5\"/>")},
        {QStringLiteral("pdf"),
         SVG("<path d=\"M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z\"/>"
             "<path d=\"M14 3v5h5\"/>"
             "<path d=\"M9 13h6M9 16h4\"/>")},
        {QStringLiteral("markdown"),
         SVG("<rect x=\"3\" y=\"3\" width=\"18\" height=\"18\" rx=\"3\"/>"
             "<path d=\"M6 16V8l3 4 3-4v8\"/>"
             "<path d=\"M15 8v6M13 12l2 2 2-2\"/>")},
        {QStringLiteral("eye"),
         SVG("<path d=\"M2 12s3.5-7 10-7 10 7 10 7-3.5 7-10 7S2 12 2 12z\"/>"
             "<circle cx=\"12\" cy=\"12\" r=\"3\"/>")},
        {QStringLiteral("clipboard"),
         SVG("<rect x=\"4.5\" y=\"4\" width=\"15\" height=\"17.5\" rx=\"2.2\"/>"
             "<path d=\"M9 4V3.2A1.2 1.2 0 0 1 10.2 2h3.6A1.2 1.2 0 0 1 15 3.2V4\"/>"
             "<path d=\"M8 9.5h5.5M8 13h5.5M8 16.5h5.5\"/>"
             "<circle cx=\"16.1\" cy=\"9.5\" r=\"0.95\" fill=\"currentColor\"/>"
             "<circle cx=\"16.1\" cy=\"13\" r=\"0.95\" fill=\"currentColor\"/>"
             "<circle cx=\"16.1\" cy=\"16.5\" r=\"0.95\" fill=\"currentColor\"/>")},
        {QStringLiteral("image"),
         SVG("<rect x=\"3\" y=\"4\" width=\"18\" height=\"16\" rx=\"2\"/>"
             "<circle cx=\"8.2\" cy=\"9.2\" r=\"1.4\"/>"
             "<path d=\"M21 15l-4.4-4.4L6 21\"/>")},
        {QStringLiteral("video"),
         SVG("<rect x=\"3\" y=\"5\" width=\"13\" height=\"14\" rx=\"2\"/>"
             "<path d=\"M16 10l5-3v10l-5-3z\"/>")},
        {QStringLiteral("play"),
         SVG("<path d=\"M8 5l11 7-11 7z\"/>")},
        {QStringLiteral("zap"),
         SVG("<path d=\"M13 2L4 14h7l-1 8 9-12h-7z\"/>")},
        {QStringLiteral("dot"),
         QString::fromUtf8("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\">"
                           "<circle cx=\"12\" cy=\"12\" r=\"5\" fill=\"currentColor\"/></svg>")},
    };
    return map;
}

#undef SVG

QHash<QString, QPixmap> &cache()
{
    static QHash<QString, QPixmap> value;
    return value;
}

bool fluentGlyphCode(const QString &name, uint *code)
{
    static const QHash<QString, uint> glyphs = {
        {QStringLiteral("star"), 0xE734},
        {QStringLiteral("star-filled"), 0xE735},
        {QStringLiteral("favorites"), 0xE728},
    };
    const auto it = glyphs.constFind(name);
    if (it == glyphs.constEnd())
        return false;
    if (code)
        *code = it.value();
    return true;
}

QPixmap renderFluentGlyph(uint code, const QColor &color, int size, qreal dpr)
{
    const int pixels = qMax(1, qRound(size * dpr));
    QPixmap result(pixels, pixels);
    result.fill(Qt::transparent);

    QFont font(QStringLiteral("Segoe Fluent Icons"));
    font.setPixelSize(qMax(8, pixels));
    QPainterPath path;
    path.addText(0, 0, font, QString(QChar(static_cast<ushort>(code))));
    path.setFillRule(Qt::WindingFill);
    const QRectF bounds = path.boundingRect();
    if (bounds.isEmpty())
        return result;

    const qreal target = pixels * 0.94;
    const qreal scale = qMin(target / bounds.width(), target / bounds.height());
    const qreal offsetX = (pixels - bounds.width() * scale) / 2.0
        - bounds.left() * scale;
    const qreal offsetY = (pixels - bounds.height() * scale) / 2.0
        - bounds.top() * scale;

    QTransform transform;
    transform.translate(offsetX, offsetY);
    transform.scale(scale, scale);
    path = transform.map(path);

    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillPath(path, color);
    painter.end();

    result.setDevicePixelRatio(dpr);
    return result;
}

} // namespace

QPixmap IconFactory::pixmap(const QString &name, const QColor &color, int size, qreal dpr)
{
    const QString key = name + QLatin1Char('|') + color.name() + QLatin1Char('|')
        + QString::number(size) + QLatin1Char('|') + QString::number(dpr);
    auto it = cache().find(key);
    if (it != cache().end())
        return it.value();

    static const bool hasFluentFont =
        QFontDatabase::families().contains(QStringLiteral("Segoe Fluent Icons"));
    uint fluentCode = 0;
    if (hasFluentFont && fluentGlyphCode(name, &fluentCode)) {
        const QPixmap result = renderFluentGlyph(fluentCode, color, size, dpr);
        cache().insert(key, result);
        return result;
    }

    QString svg = icons().value(name);
    if (svg.isEmpty())
        return {};

    svg.replace(QStringLiteral("currentColor"), color.name(QColor::HexRgb));

    const int pixels = qMax(1, qRound(size * dpr));
    QPixmap result(pixels, pixels);
    result.fill(Qt::transparent);

    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QSvgRenderer renderer(svg.toUtf8());
    renderer.render(&painter, QRectF(0, 0, pixels, pixels));
    painter.end();

    result.setDevicePixelRatio(dpr);
    cache().insert(key, result);
    return result;
}

QIcon IconFactory::icon(const QString &name, const QColor &color, int size)
{
    qreal dpr = 1.0;
    if (QScreen *screen = QGuiApplication::primaryScreen())
        dpr = screen->devicePixelRatio();
    return QIcon(pixmap(name, color, size, dpr));
}
