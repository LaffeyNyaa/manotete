#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace mano::engine::ui::text_detail {

/** Decodes the code point starting at `offset`, advancing past it; malformed
    bytes yield the missing-glyph code point instead of failing, so the text
    engine can always measure and draw something. */
std::size_t decode_utf8(std::string_view text, std::size_t offset,
                        std::uint32_t &codepoint);

/** Whether a code point occupies a full-width cell, which decides the
    line-breaking and the automatic spacing of the rendered text. */
bool is_wide(std::uint32_t codepoint);

} // namespace mano::engine::ui::text_detail
