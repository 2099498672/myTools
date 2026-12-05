#pragma once

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QString>

namespace IconFactory {

QPixmap pixmap(const QString &name, const QColor &color, int size, qreal dpr = 1.0);
QIcon icon(const QString &name, const QColor &color, int size = 16);

} // namespace IconFactory
