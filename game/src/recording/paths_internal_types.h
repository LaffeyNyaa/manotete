#ifndef MANOTETE_GAME_RECORDING_PATHS_INTERNAL_TYPES_H
#define MANOTETE_GAME_RECORDING_PATHS_INTERNAL_TYPES_H

#include <string_view>

namespace manotete::game::recording {
/// A proposed path component and the stand-in when it sanitizes away; bundled
/// so a swapped pair cannot compile.
struct component_text {
    std::string_view value;
    std::string_view fallback;
};
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_PATHS_INTERNAL_TYPES_H
