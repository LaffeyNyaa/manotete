#ifndef MANOTETE_ENGINE_UI_TEXT_LAYOUT_H
#define MANOTETE_ENGINE_UI_TEXT_LAYOUT_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui::text_detail {
struct text_engine_state;

inline constexpr int maximum_cache_entries = 1024;

/** Floor for the natural line height: full-width glyphs fill the em, so a font
    whose ascent plus descent falls short would overlap the next line. */
inline constexpr float wide_line_ratio = 1.2f;

/** The ellipsis that marks a shortened run; the layout and `elide` both append
    it, so the code point and the encoded bytes live along the layout itself. */
inline constexpr std::uint32_t ellipsis_codepoint = 0x2026u;

inline constexpr std::string_view ellipsis_text = "\xE2\x80\xA6";

/** One laid-out text run, with the metrics `draw`, `measure` and `elide` read.
 */
struct text_layout {
    std::vector<std::string> lines;
    std::vector<float> line_widths;

    /** Source code point index of each line, so the reveal stays in step with
        the text even where a wrap dropped a space or a line break sits. */
    std::vector<std::size_t> line_starts;

    float width = 0.0f;
    float height = 0.0f;
};

/** A caret position in the laid-out text: the visual row and the byte offset
    inside that row's line text, which is what caret_offset/caret_index read. */
struct text_row_position {
    std::size_t row = 0;
    std::size_t column = 0;
};

/** Maps a source byte offset of `text` to the visual row that paints it and
    the byte column inside that row; an offset that sits in the spaces a wrap
    dropped, or on the '\n' that ends the row, clamps to the end of that row
    instead of jumping to the next one. */
text_row_position text_row_at(const text_layout &layout, std::string_view text,
                              std::size_t offset);

/** Maps a visual row and a byte column inside its line text back to the source
    byte offset of `text`; a row or column past the layout clamps to its end. */
std::size_t text_offset_at(const text_layout &layout, std::string_view text,
                           std::size_t row, std::size_t column);

/** The layout of one text run under one style and box width, built on first use
    and cached for later frames. The shared owner keeps the layout alive even
    after a later lookup evicts its cache entry. */
std::shared_ptr<const text_layout>
get_layout(text_engine_state &state, std::string_view text,
           const text_style &style, float width, bool wrap, bool ellipsis);
} // namespace manotete::engine::ui::text_detail

#endif // MANOTETE_ENGINE_UI_TEXT_LAYOUT_H
