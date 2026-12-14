#pragma once

#include "core/core.hpp"
#include <QWidget>

namespace textscope {
std::optional<Filter> editFilter(QWidget *parent, const Filter &initial, const QStringList &history,
                                 bool finding = false, bool adding = false);

}
