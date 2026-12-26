#ifndef MANOTETE_ENGINE_UI_TEXT_LAYOUT_BUILDER_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_UI_TEXT_LAYOUT_BUILDER_INTERNAL_TYPES_H

#include <cstddef>
#include <string_view>

#include "manotete/engine/ui/text_engine_state.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/text_layout_builder.h"

namespace manotete::engine::ui::text_detail {
/// One indivisible piece of the run: a byte range the placer only ever
/// consumes whole, so a soft break can never land inside a multi-byte
/// glyph.
struct text_layout_builder::line_unit {
    std::size_t offset = 0;
    std::size_t length = 0;
    float advance = 0.0F;
    unit_kind kind = unit_kind::Narrow;
};

/// Everything the three layout stages share. The scanner only reads `text`,
/// `cursor`, `face`, `size` and `state`; the placer owns the row in progress
/// (`line_begin`, `line_width`, `break_width`, `last_break`) and the
/// running code point count (`consumed`, `line_start`) that keeps the caret
/// in step with the source; the finisher needs the style, the width limit
/// and the flags again because the ellipsis rule only applies to the last
/// row and only outside wrapping. Splitting those lifetimes into separate
/// locals would mean re-deriving them at every row boundary, and any
/// re-derivation that rounds or recounts differently moves a break.
struct text_layout_builder::line_builder {
    text_engine_state *state;
    const text_style *style;
    std::string_view text;
    text_layout *out;
    font_face face;
    float size = 0.0F;
    float limit = 0.0F;
    bool wrap = false;
    bool ellipsis = false;
    std::size_t cursor = 0;
    std::size_t consumed = 0;
    std::size_t line_begin = 0;
    std::size_t line_start = 0;
    float line_width = 0.0F;
    float break_width = 0.0F;
    std::size_t last_break = std::string_view::npos;
};
} // namespace manotete::engine::ui::text_detail

#endif // MANOTETE_ENGINE_UI_TEXT_LAYOUT_BUILDER_INTERNAL_TYPES_H
