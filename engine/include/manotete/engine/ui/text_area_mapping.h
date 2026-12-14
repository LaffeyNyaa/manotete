#ifndef MANOTETE_ENGINE_UI_TEXT_AREA_MAPPING_H
#define MANOTETE_ENGINE_UI_TEXT_AREA_MAPPING_H

#include <cstddef>
#include <string_view>
#include <utility>

#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_layout.h"

namespace manotete::engine::ui::text_detail {
/** The painted row band a click or a caret maps through: the first row's top
    and the step between rows travel as one value, so neither can be swapped
    for the other or for a raw y coordinate. */
struct row_grid {
    float first_top = 0.0f;
    float row_step = 0.0f;
};

/** The visual row whose band holds `y`, taken from the row tops the area
    painted with the eased scroll, so a click aims at the pixels on screen. */
std::size_t row_at_y(const text_layout &layout, const row_grid &grid, float y);

/** The visual row and the byte column inside its own line text that a pointer
    lands on; the row keeps the click on painted text instead of blank space. */
text_row_position pointer_position(text_engine &engine,
                                   const text_layout &layout,
                                   const text_style &style, const rect &content,
                                   float scroll_shown, float row_step,
                                   const point &at);

/** The source byte offset a pointer lands on, so a click leaves the caret on a
    code point the wrapped row can paint. */
std::size_t offset_at_pointer(text_engine &engine, const text_layout &layout,
                              std::string_view run, const text_style &style,
                              const rect &content, float scroll_shown,
                              float row_step, const point &at);

/** The source byte range of the word under a click on one visual row: a run of
    code points that are neither wide nor a space, a single wide code point, or
    a run of spaces, so a double click selects what the row paints. */
std::pair<std::size_t, std::size_t> word_at(const text_layout &layout,
                                            std::string_view run,
                                            const text_row_position &position);

/** The caret's visual spot: its row, the byte column inside that row's line
    text, and the offset the paint uses for both. */
struct caret_spot {
    std::size_t row = 0;
    std::size_t column = 0;
    float x = 0.0f;
    float top = 0.0f;
};

caret_spot caret_spot_of(text_engine &engine, const text_layout &layout,
                         std::string_view run, const text_style &style,
                         const row_grid &grid, std::size_t offset);
} // namespace manotete::engine::ui::text_detail

#endif // MANOTETE_ENGINE_UI_TEXT_AREA_MAPPING_H
