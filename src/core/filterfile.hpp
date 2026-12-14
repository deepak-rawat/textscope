#pragma once

#include "core.hpp"

namespace textscope {
struct FilterFile {
    std::vector<Filter> filters;
    bool filteredOnly = false;
    QMap<QString, QString> attributes;
};

FilterFile readFilters(const QByteArray &xml);
FilterFile loadFilters(const QString &path);
QByteArray writeFilters(const FilterFile &file);
void saveFilters(const QString &path, const FilterFile &file);
}
