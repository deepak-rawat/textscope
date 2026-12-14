#pragma once

#include <Qt>

namespace textscope {
inline Qt::KeyboardModifier commandModifier() {
    // Qt maps ControlModifier to Command on macOS.
    return Qt::ControlModifier;
}

}
