#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "mano/engine/ui/types.h"

namespace mano::engine::ui::text_detail {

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

    /** Layout clock reading of the last use; the cache evicts the oldest. */
    std::uint64_t used = 0;
};

/** The layout of one text run under one style and box width, built on first use
    and cached for later frames. */
const text_layout &get_layout(text_engine_state &state, std::string_view text,
                              const text_style &style, float width, bool wrap,
                              bool ellipsis);

} // namespace mano::engine::ui::text_detail
