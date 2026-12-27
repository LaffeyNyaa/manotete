#ifndef MANOTETE_ENGINE_UI_TEXT_UNICODE_H
#define MANOTETE_ENGINE_UI_TEXT_UNICODE_H

#include <cstdint>

namespace manotete::engine::ui {
/// Whether a code point occupies a full-width cell, which decides the
/// line-breaking and the automatic spacing of the rendered text.
bool is_wide(std::uint32_t codepoint);
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_TEXT_UNICODE_H
