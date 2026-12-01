#include "text_unicode.h"

namespace mano::engine::ui::text_detail {

namespace {

constexpr std::uint32_t missing_codepoint = 0x003Fu;

} // namespace

std::size_t decode_utf8(std::string_view text, std::size_t offset,
                        std::uint32_t &codepoint) {
    const auto lead = static_cast<unsigned char>(text[offset]);
    int extra = 0;
    std::uint32_t value = 0;

    if (lead < 0x80u) {
        codepoint = lead;
        return offset + 1;
    } else if ((lead & 0xE0u) == 0xC0u) {
        value = lead & 0x1Fu;
        extra = 1;
    } else if ((lead & 0xF0u) == 0xE0u) {
        value = lead & 0x0Fu;
        extra = 2;
    } else if ((lead & 0xF8u) == 0xF0u) {
        value = lead & 0x07u;
        extra = 3;
    } else {
        codepoint = missing_codepoint;
        return offset + 1;
    }

    std::size_t cursor = offset + 1;

    for (int index = 0; index < extra; ++index) {
        if (cursor >= text.size()) {
            codepoint = missing_codepoint;
            return text.size();
        }

        const auto next = static_cast<unsigned char>(text[cursor]);

        if ((next & 0xC0u) != 0x80u) {
            codepoint = missing_codepoint;
            return cursor;
        }

        value = (value << 6) | (next & 0x3Fu);
        ++cursor;
    }

    codepoint = value;
    return cursor;
}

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

} // namespace mano::engine::ui::text_detail
