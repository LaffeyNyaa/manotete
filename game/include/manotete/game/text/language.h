#pragma once

#include <cstddef>
#include <string_view>

#include "manotete/engine/core/utf8.h"

namespace manotete::game::text {

/** Local speech synthesis only needs to know whether the text already matches
    the requested voice language, so the first identifying code point decides.
 */
inline std::string_view guess_language(std::string_view text) {
    std::size_t offset = 0;

    while (offset < text.size()) {
        const engine::core::utf8_codepoint point =
            engine::core::utf8_decode(text, offset);

        offset += point.length;

        const char32_t codepoint = point.code;

        if (codepoint == 0) {
            break;
        }

        if ((codepoint >= 0x3400 && codepoint <= 0x4DBF) ||
            (codepoint >= 0x4E00 && codepoint <= 0x9FFF) ||
            (codepoint >= 0xF900 && codepoint <= 0xFAFF) ||
            (codepoint >= 0x20000 && codepoint <= 0x3FA1F)) {
            return "zh";
        }

        if (codepoint >= 0x3040 && codepoint <= 0x30FF) {
            return "ja";
        }

        if ((codepoint >= 0x1100 && codepoint <= 0x11FF) ||
            (codepoint >= 0x3130 && codepoint <= 0x318F) ||
            (codepoint >= 0xA960 && codepoint <= 0xA97F) ||
            (codepoint >= 0xAC00 && codepoint <= 0xD7AF)) {
            return "ko";
        }

        if (codepoint >= 0x400 && codepoint <= 0x4FF) {
            return "ru";
        }
    }

    return "en";
}

} // namespace manotete::game::text
