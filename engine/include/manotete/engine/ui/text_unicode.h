#pragma once

#include <cstdint>

namespace manotete::engine::ui::text_detail {

/** Whether a code point occupies a full-width cell, which decides the
    line-breaking and the automatic spacing of the rendered text. */
bool is_wide(std::uint32_t codepoint);

} // namespace manotete::engine::ui::text_detail
