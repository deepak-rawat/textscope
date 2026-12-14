#include "settings.hpp"
#include "core/configfile.hpp"
#include <QFileInfo>
#include <QFontDatabase>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <QTextCodec>

namespace textscope {
void migrateLegacySettings(QSettings &settings, QSettings &legacy) {
    const auto existing = settings.allKeys();
    if (settings.status() != QSettings::NoError)
        config::fail("Unable to load TextScope application settings");
    if (!existing.isEmpty())
        return;
    const auto keys = legacy.allKeys();
    if (legacy.status() != QSettings::NoError)
        config::fail("Unable to read legacy application settings");
    for (const auto &key : keys)
        settings.setValue(key, legacy.value(key));
    if (legacy.status() != QSettings::NoError)
        config::fail("Unable to read legacy application settings");
    settings.sync();
    if (settings.status() != QSettings::NoError)
        config::fail("Unable to save migrated TextScope application settings");
}

Preferences loadPreferences(QSettings &settings) {
    Preferences p;
    p.font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
#ifdef Q_OS_WIN
    if (QFontDatabase::families().contains(QStringLiteral("Consolas")))
        p.font.setFamily(QStringLiteral("Consolas"));
    p.font.setPointSizeF(10);
    p.font.setWeight(QFont::Medium);
#endif
    p.font = settings.value("font", p.font).value<QFont>();
    p.encoding = settings.value("encoding", p.encoding).toByteArray();
    p.zoom = qBound(25, settings.value("zoom", 100).toInt(), 400);
    p.tabWidth = qBound(1, settings.value("tabWidth", 4).toInt(), 32);
    p.markerVisibility = qBound(0, settings.value("markerVisibility", 2).toInt(), 2);
    p.lineNumbers = settings.value("lineNumbers", true).toBool();
    p.tooltips = settings.value("tooltips", true).toBool();
    p.copyLineNumbers = settings.value("copyLineNumbers", false).toBool();
    p.confirmReplacement = settings.value("confirmReplacement", true).toBool();
    p.rememberLayout = settings.value("rememberLayout", true).toBool();
    p.fullPathTitle = settings.value("fullPathTitle", false).toBool();
    p.markToggleChanges = settings.value("markToggleChanges", true).toBool();
    p.textColor = settings.value("textColor", p.textColor).value<QColor>();
    p.windowColor = settings.value("windowColor", p.windowColor).value<QColor>();
    p.selectionColor = settings.value("selectionColor", p.selectionColor).value<QColor>();
    p.selectionTextColor =
        settings.value("selectionTextColor", p.selectionTextColor).value<QColor>();
    return p;
}

void savePreferences(QSettings &settings, const Preferences &p) {
    settings.setValue("font", p.font);
    settings.setValue("encoding", p.encoding);
    settings.setValue("zoom", p.zoom);
    settings.setValue("tabWidth", p.tabWidth);
    settings.setValue("markerVisibility", p.markerVisibility);
    settings.setValue("lineNumbers", p.lineNumbers);
    settings.setValue("tooltips", p.tooltips);
    settings.setValue("copyLineNumbers", p.copyLineNumbers);
    settings.setValue("confirmReplacement", p.confirmReplacement);
    settings.setValue("rememberLayout", p.rememberLayout);
    settings.setValue("fullPathTitle", p.fullPathTitle);
    settings.setValue("markToggleChanges", p.markToggleChanges);
    settings.setValue("textColor", p.textColor);
    settings.setValue("windowColor", p.windowColor);
    settings.setValue("selectionColor", p.selectionColor);
    settings.setValue("selectionTextColor", p.selectionTextColor);
    settings.sync();
    if (settings.status() != QSettings::NoError)
        config::fail("Unable to persist application settings.");
}

QByteArray writePreferences(const Preferences &p) {
    QByteArray bytes;
    QXmlStreamWriter xml(&bytes);
    xml.setAutoFormatting(true);
    xml.writeStartDocument();
    xml.writeStartElement("TextScope");
    xml.writeAttribute("version", "1");
    const auto option = [&xml](const QString &name, const QString &value) {
        xml.writeStartElement("option");
        xml.writeAttribute("name", name);
        xml.writeAttribute("value", value);
        xml.writeEndElement();
    };
    option("Font", p.font.toString());
    option("DefaultEncodingName", QString::fromLatin1(p.encoding));
    option("ZoomPercent", QString::number(p.zoom));
    option("TabSize", QString::number(p.tabWidth));
    option("ShowMarkers", QString::number(p.markerVisibility));
    option("ShowLineNumbers", config::yesNo(p.lineNumbers));
    option("ShowFilterToolTip", config::yesNo(p.tooltips));
    option("CopyLineNumbers", config::yesNo(p.copyLineNumbers));
    option("ConfirmReplacement", config::yesNo(p.confirmReplacement));
    option("RememberFilterColumnLayout", config::yesNo(p.rememberLayout));
    option("FullPathTitle", config::yesNo(p.fullPathTitle));
    option("MarkToggleChanges", config::yesNo(p.markToggleChanges));
    option("WindowTextColor", p.textColor.name());
    option("WindowColor", p.windowColor.name());
    option("HighlightColor", p.selectionColor.name());
    option("HighlightTextColor", p.selectionTextColor.name());
    xml.writeEndElement();
    xml.writeEndDocument();
    return bytes;
}

Preferences readPreferences(const QByteArray &bytes, Preferences p) {
    QXmlStreamReader xml(bytes);
    if (!xml.readNextStartElement() ||
        (xml.name() != u"TextScope" && xml.name() != u"TextAnalysisTool.Qt"))
        config::fail("Unsupported preferences schema. Use a TextScope XML export.");
    while (xml.readNextStartElement()) {
        if (xml.name() != u"option")
            config::fail("Unrecognized preferences element.");
        const auto name = xml.attributes().value("name").toString();
        const auto value = xml.attributes().value("value").toString();
        if (name == "Font") {
            if (!p.font.fromString(value))
                config::fail("Invalid font.");
        } else if (name == "DefaultEncodingName")
            p.encoding = value.toLatin1();
        else if (name == "ZoomPercent")
            p.zoom = config::integer(value, 25, 400);
        else if (name == "TabSize")
            p.tabWidth = config::integer(value, 1, 32);
        else if (name == "ShowMarkers")
            p.markerVisibility = config::integer(value, 0, 2);
        else if (name == "ShowLineNumbers")
            p.lineNumbers = config::boolean(value);
        else if (name == "ShowFilterToolTip")
            p.tooltips = config::boolean(value);
        else if (name == "CopyLineNumbers")
            p.copyLineNumbers = config::boolean(value);
        else if (name == "ConfirmReplacement")
            p.confirmReplacement = config::boolean(value);
        else if (name == "RememberFilterColumnLayout")
            p.rememberLayout = config::boolean(value);
        else if (name == "FullPathTitle")
            p.fullPathTitle = config::boolean(value);
        else if (name == "MarkToggleChanges")
            p.markToggleChanges = config::boolean(value);
        else if (name == "WindowTextColor")
            p.textColor = config::color(value);
        else if (name == "WindowColor")
            p.windowColor = config::color(value);
        else if (name == "HighlightColor")
            p.selectionColor = config::color(value);
        else if (name == "HighlightTextColor")
            p.selectionTextColor = config::color(value);
        else
            config::fail("Unsupported preferences option: " + name);
        xml.skipCurrentElement();
    }
    while (!xml.atEnd())
        xml.readNext();
    config::checkXml(xml);
    if (!QTextCodec::codecForName(p.encoding))
        config::fail("Unsupported default encoding: " + QString::fromLatin1(p.encoding));
    return p;
}

QStringList recentFiles(QSettings &settings, const QString &key) {
    return settings.value(key).toStringList();
}

void rememberFile(QSettings &settings, const QString &key, const QString &path) {
    auto list = recentFiles(settings, key);
    const auto absolute = QFileInfo(path).absoluteFilePath();
    list.removeAll(absolute);
    list.prepend(absolute);
    while (list.size() > 12)
        list.removeLast();
    settings.setValue(key, list);
}
}
