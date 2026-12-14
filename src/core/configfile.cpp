#include "configfile.hpp"
#include <QFile>
#include <QSaveFile>
#include <QXmlStreamReader>
#include <stdexcept>

namespace textscope {
namespace config {
[[noreturn]] void fail(const QString &message) {
    throw std::runtime_error(message.toStdString());
}

bool boolean(const QString &value) {
    const auto v = value.toLower();
    if (v == "y" || v == "true" || v == "1")
        return true;
    if (v == "n" || v == "false" || v == "0")
        return false;
    fail("Invalid boolean: " + value);
}

int integer(const QString &value, int minimum, int maximum) {
    bool ok = false;
    const int result = value.toInt(&ok);
    if (!ok || result < minimum || result > maximum)
        fail("Value is outside its supported range: " + value);
    return result;
}

QColor color(QString value) {
    if (!value.startsWith('#') && (value.size() == 6 || value.size() == 8))
        value.prepend('#');
    const QColor result(value);
    if (!result.isValid())
        fail("Invalid color: " + value);
    return result;
}

void checkXml(QXmlStreamReader &xml) {
    if (xml.hasError())
        fail(QString("XML line %1: %2").arg(xml.lineNumber()).arg(xml.errorString()));
}

QString yesNo(bool value) {
    return value ? "y" : "n";
}
}

QByteArray readSmallFile(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        config::fail(file.errorString());
    if (file.size() > 16 * 1024 * 1024)
        config::fail("Configuration file exceeds 16 MiB.");
    const auto bytes = file.readAll();
    if (file.error() != QFileDevice::NoError)
        config::fail(file.errorString());
    return bytes;
}

void writeFileAtomically(const QString &path, const QByteArray &bytes) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        config::fail("Cannot save " + path + ": " + file.errorString());
}

}
