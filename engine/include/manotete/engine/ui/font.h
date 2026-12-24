#ifndef MANOTETE_ENGINE_UI_FONT_H
#define MANOTETE_ENGINE_UI_FONT_H

#include <string>

namespace manotete::engine::ui {
/// @return System body-font path, or empty when none is found.
std::string find_body_path();

/// @return System title-font path, or empty when none is found.
std::string find_title_path();

/// @return System CJK fallback font path, or empty when none is found.
std::string find_fallback_path();
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_FONT_H
