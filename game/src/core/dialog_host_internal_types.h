#ifndef MANOTETE_GAME_CORE_DIALOG_HOST_INTERNAL_TYPES_H
#define MANOTETE_GAME_CORE_DIALOG_HOST_INTERNAL_TYPES_H

#include <string>
#include <string_view>

#include "manotete/game/core/dialog_host.h"

namespace manotete::game::core {
/// A dialog's localized filter label and the extension pattern it maps to,
/// bundled so a swapped pair cannot compile.
struct dialog_filter_source {
    std::string_view name_key;
    std::string_view pattern;
};

/// A dialog the callback finished, bundled so a picked path never travels
/// without the job it was picked for.
struct dialog_result {
    std::string path;
    dialog_kind kind = dialog_kind::None;
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_DIALOG_HOST_INTERNAL_TYPES_H
