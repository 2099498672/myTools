#pragma once

#include <QString>
#include <QStringList>

namespace PdfHistory {

QStringList files();
void add(const QString &path);
void remove(const QString &path);
int limit();
void setLimit(int limit);
void trim();

} // namespace PdfHistory
