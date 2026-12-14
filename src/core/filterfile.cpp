#include "filterfile.hpp"
#include "configfile.hpp"
#include <QUuid>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

namespace textscope {
FilterFile readFilters(const QByteArray &bytes) {
    if (bytes.size() > 16 * 1024 * 1024)
        config::fail("Filter files must be smaller than 16 MiB.");
    QXmlStreamReader xml(bytes);
    FilterFile result;
    if (!xml.readNextStartElement() || xml.name() != u"TextAnalysisTool.NET")
        config::fail("Not a TextAnalysisTool.NET filter file.");
    for (const auto &attr : xml.attributes())
        result.attributes.insert(attr.name().toString(), attr.value().toString());
    if (result.attributes.contains("showOnlyFilteredLines"))
        result.filteredOnly = config::boolean(result.attributes.value("showOnlyFilteredLines"));
    bool foundFilters = false;
    while (xml.readNextStartElement()) {
        if (xml.name() != u"filters")
            config::fail("Unrecognized filter-file element: " + xml.name().toString());
        if (foundFilters)
            config::fail("Duplicate filters element.");
        foundFilters = true;
        while (xml.readNextStartElement()) {
            if (xml.name() != u"filter")
                config::fail("Unrecognized filter element: " + xml.name().toString());
            if (result.filters.size() >= 65536)
                config::fail("Too many filters.");
            Filter filter;
            filter.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            QMap<QString, QString> attrs;
            for (const auto &attr : xml.attributes())
                attrs.insert(attr.name().toString(), attr.value().toString());
            const auto type = attrs.take("type");
            if (type == "matches_text") {
                filter.pattern = attrs.take("text");
            } else if (type == "marked") {
                filter.kind = Filter::Kind::Marker;
                filter.marker = config::integer(attrs.take("marker"), 1, 8) - 1;
            } else {
                config::fail("Unsupported filter type: " + type);
            }
            if (attrs.contains("enabled"))
                filter.enabled = config::boolean(attrs.take("enabled"));
            if (attrs.contains("excluding"))
                filter.excluding = config::boolean(attrs.take("excluding"));
            if (attrs.contains("case_sensitive"))
                filter.caseSensitive = config::boolean(attrs.take("case_sensitive"));
            if (attrs.contains("regex"))
                filter.regularExpression = config::boolean(attrs.take("regex"));
            filter.description = attrs.take("description");
            if (attrs.contains("foreColor"))
                filter.foreground = config::color(attrs.take("foreColor"));
            if (attrs.contains("backColor"))
                filter.background = config::color(attrs.take("backColor"));
            if (attrs.contains("color")) {
                const auto legacy = config::color(attrs.take("color"));
                if (!filter.background)
                    filter.background = legacy;
            }
            filter.extraAttributes = attrs;
            validateFilter(filter);
            result.filters.push_back(std::move(filter));
            xml.skipCurrentElement();
        }
    }
    while (!xml.atEnd())
        xml.readNext();
    config::checkXml(xml);
    if (!foundFilters)
        config::fail("The filter file has no filters element.");
    return result;
}

QByteArray writeFilters(const FilterFile &file) {
    QByteArray bytes;
    QXmlStreamWriter xml(&bytes);
    xml.setAutoFormatting(true);
    xml.writeStartDocument();
    xml.writeStartElement("TextAnalysisTool.NET");
    auto attrs = file.attributes;
    if (!attrs.contains("version"))
        attrs.insert("version", "2025-11-21");
    attrs.insert("showOnlyFilteredLines", file.filteredOnly ? "True" : "False");
    for (auto it = attrs.cbegin(); it != attrs.cend(); ++it)
        xml.writeAttribute(it.key(), it.value());
    xml.writeStartElement("filters");
    for (const auto &filter : file.filters) {
        validateFilter(filter);
        xml.writeStartElement("filter");
        auto extra = filter.extraAttributes;
        const QStringList reserved{"enabled",   "excluding", "description", "foreColor",
                                   "backColor", "color",     "type",        "case_sensitive",
                                   "regex",     "text",      "marker"};
        for (const auto &key : reserved)
            extra.remove(key);
        for (auto it = extra.cbegin(); it != extra.cend(); ++it)
            xml.writeAttribute(it.key(), it.value());
        xml.writeAttribute("enabled", config::yesNo(filter.enabled));
        xml.writeAttribute("excluding", config::yesNo(filter.excluding));
        xml.writeAttribute("description", filter.description);
        if (filter.foreground)
            xml.writeAttribute("foreColor", filter.foreground->name().mid(1));
        if (filter.background)
            xml.writeAttribute("backColor", filter.background->name().mid(1));
        if (filter.kind == Filter::Kind::Marker) {
            xml.writeAttribute("type", "marked");
            xml.writeAttribute("marker", QString::number(filter.marker + 1));
        } else {
            xml.writeAttribute("type", "matches_text");
            xml.writeAttribute("case_sensitive", config::yesNo(filter.caseSensitive));
            xml.writeAttribute("regex", config::yesNo(filter.regularExpression));
            xml.writeAttribute("text", filter.pattern);
        }
        xml.writeEndElement();
    }
    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeEndDocument();
    return bytes;
}

FilterFile loadFilters(const QString &path) {
    return readFilters(readSmallFile(path));
}
void saveFilters(const QString &path, const FilterFile &file) {
    writeFileAtomically(path, writeFilters(file));
}

}
