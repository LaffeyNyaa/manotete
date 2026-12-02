#pragma once

#include <cstdint>

namespace mano::engine::ui::text_detail {

/** Whether a code point occupies a full-width cell, which decides the
    line-breaking and the automatic spacing of the rendered text. */
bool is_wide(std::uint32_t codepoint);

} // namespace mano::engine::ui::text_detail
