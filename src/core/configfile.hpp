#pragma once

#include <QByteArray>
#include <QColor>
#include <QString>
#include <QXmlStreamReader>

namespace textscope {
void writeFileAtomically(const QString &path, const QByteArray &bytes);
QByteArray readSmallFile(const QString &path);

namespace config {
[[noreturn]] void fail(const QString &message);
bool boolean(const QString &value);
int integer(const QString &value, int minimum, int maximum);
QColor color(QString value);
void checkXml(QXmlStreamReader &xml);
QString yesNo(bool value);
}
}
