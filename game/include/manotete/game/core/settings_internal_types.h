#ifndef MANOTETE_GAME_CORE_SETTINGS_INTERNAL_TYPES_H
#define MANOTETE_GAME_CORE_SETTINGS_INTERNAL_TYPES_H

#include <string_view>

namespace manotete::game::core {
/// Names the setting a bad provider id came from and the id it falls back to.
/// One struct because both are views: swapped, the log would blame the value it
/// is about to write.
struct provider_reset {
    std::string_view field;
    std::string_view fallback;
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_SETTINGS_INTERNAL_TYPES_H
