#include "manotete/engine/ui/text_unicode.h"

#include <cstdint>

namespace manotete::engine::ui::text_detail {
bool is_wide(std::uint32_t codepoint) {
    return (codepoint >= 0x1100U && codepoint <= 0x115FU) ||
           (codepoint >= 0x2E80U && codepoint <= 0xA4CFU) ||
           (codepoint >= 0xAC00U && codepoint <= 0xD7A3U) ||
           (codepoint >= 0xF900U && codepoint <= 0xFAFFU) ||
           (codepoint >= 0xFE30U && codepoint <= 0xFE4FU) ||
           (codepoint >= 0xFF00U && codepoint <= 0xFF60U) ||
           (codepoint >= 0xFFE0U && codepoint <= 0xFFE6U) ||
           (codepoint >= 0x20000U && codepoint <= 0x3FFFDU);
}
} // namespace manotete::engine::ui::text_detail
