#include "manotete/engine/ui/text_unicode.h"

namespace manotete::engine::ui::text_detail {

bool is_wide(std::uint32_t codepoint) {
    return (codepoint >= 0x1100u && codepoint <= 0x115Fu) ||
           (codepoint >= 0x2E80u && codepoint <= 0xA4CFu) ||
           (codepoint >= 0xAC00u && codepoint <= 0xD7A3u) ||
           (codepoint >= 0xF900u && codepoint <= 0xFAFFu) ||
           (codepoint >= 0xFE30u && codepoint <= 0xFE4Fu) ||
           (codepoint >= 0xFF00u && codepoint <= 0xFF60u) ||
           (codepoint >= 0xFFE0u && codepoint <= 0xFFE6u) ||
           (codepoint >= 0x20000u && codepoint <= 0x3FFFDu);
}

} // namespace manotete::engine::ui::text_detail
