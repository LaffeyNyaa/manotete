#ifndef MANOTETE_ENGINE_UI_FONT_H
#define MANOTETE_ENGINE_UI_FONT_H

#include <string>

namespace manotete::engine::ui {
/** Discovers a system font file for body text; empty when none is found. */
std::string find_body_path();

/** Discovers a system font file for titles; empty when none is found. */
std::string find_title_path();

/** Discovers a CJK-capable fallback font file; empty when none is found. */
std::string find_fallback_path();
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_FONT_H
