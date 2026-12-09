#pragma once

#include <cstddef>
#include <cstring>
#include <string>
#include <string_view>

namespace manotete::engine::core {

/** The byte offset just past the code point starting at `offset`; a truncated
    sequence advances by one byte so callers always make progress. */
inline std::size_t utf8_next(std::string_view text, std::size_t offset) {
    if (offset >= text.size()) {
        return text.size();
    }

    ++offset;

    while (offset < text.size() &&
           (static_cast<unsigned char>(text[offset]) & 0xC0u) == 0x80u) {
        ++offset;
    }

    return offset;
}

/** The byte offset of the code point before `offset`, snapping to the start of
    its lead byte. */
inline std::size_t utf8_previous(std::string_view text, std::size_t offset) {
    if (offset == 0) {
        return 0;
    }

    --offset;

    while (offset > 0 &&
           (static_cast<unsigned char>(text[offset]) & 0xC0u) == 0x80u) {
        --offset;
    }

    return offset;
}

/** The byte length of the code point at the start of a NUL-terminated text;
    one byte when the sequence is truncated. */
inline std::size_t utf8_step(const char *text) {
    const auto lead = static_cast<unsigned char>(text[0]);
    std::size_t length = 1;

    if (lead >= 0xF0u) {
        length = 4;
    } else if (lead >= 0xE0u) {
        length = 3;
    } else if (lead >= 0xC0u) {
        length = 2;
    }

    for (std::size_t index = 1; index < length; ++index) {
        if (text[index] == '\0' ||
            (static_cast<unsigned char>(text[index]) & 0xC0u) != 0x80u) {
            return 1;
        }
    }

    return length;
}

/** One code point decoded from a UTF-8 text; `length` is zero at the end. */
struct utf8_codepoint {
    char32_t code = 0;
    std::size_t length = 0;
};

/** Decodes the code point at `offset`. A malformed or truncated sequence
    decodes as U+FFFD and consumes one byte, so callers always make progress and
    every decoder in the project agrees on the replacement policy. */
inline utf8_codepoint utf8_decode(std::string_view text, std::size_t offset) {
    if (offset >= text.size()) {
        return {};
    }

    const auto lead = static_cast<unsigned char>(text[offset]);
    std::size_t length = 0;
    char32_t code = 0;

    if (lead < 0x80u) {
        code = lead;
        length = 1;
    } else if ((lead & 0xE0u) == 0xC0u) {
        code = lead & 0x1Fu;
        length = 2;
    } else if ((lead & 0xF0u) == 0xE0u) {
        code = lead & 0x0Fu;
        length = 3;
    } else if ((lead & 0xF8u) == 0xF0u) {
        code = lead & 0x07u;
        length = 4;
    } else {
        return {U'\uFFFD', 1};
    }

    if (offset + length > text.size()) {
        return {U'\uFFFD', 1};
    }

    for (std::size_t index = 1; index < length; ++index) {
        const auto continuation =
            static_cast<unsigned char>(text[offset + index]);

        if ((continuation & 0xC0u) != 0x80u) {
            return {U'\uFFFD', 1};
        }

        code = (code << 6) | (continuation & 0x3Fu);
    }

    const char32_t minimum =
        length == 2 ? 0x80u : (length == 3 ? 0x800u : 0x10000u);

    if ((length > 1 && code < minimum) || code > 0x10FFFFu ||
        (code >= 0xD800u && code <= 0xDFFFu)) {
        return {U'\uFFFD', 1};
    }

    return {code, length};
}

/** The code point count of a NUL-terminated text. */
inline std::size_t utf8_count(const char *text) {
    if (text == nullptr) {
        return 0;
    }

    std::size_t count = 0;
    std::size_t offset = 0;

    while (text[offset] != '\0') {
        offset += utf8_step(text + offset);
        ++count;
    }

    return count;
}

/** Copies the first `count` code points of a NUL-terminated text into `out`,
    never splitting one and never writing past `capacity`. */
inline void utf8_prefix(const char *text, std::size_t count, char *out,
                        std::size_t capacity) {
    if (out == nullptr || capacity == 0) {
        return;
    }

    out[0] = '\0';

    if (text == nullptr) {
        return;
    }

    std::size_t written = 0;
    std::size_t index = 0;

    while (index < count && text[written] != '\0') {
        const std::size_t step = utf8_step(text + written);

        if (written + step >= capacity) {
            break;
        }

        written += step;
        ++index;
    }

    std::memcpy(out, text, written);
    out[written] = '\0';
}

/** The byte offset of the `index`th code point. */
inline std::size_t utf8_byte_at(std::string_view text, std::size_t index) {
    std::size_t offset = 0;

    while (index > 0 && offset < text.size()) {
        offset = utf8_next(text, offset);
        --index;
    }

    return offset;
}

/** The number of code points before the byte offset `byte`. */
inline std::size_t utf8_codepoints_before(std::string_view text,
                                          std::size_t byte) {
    std::size_t index = 0;
    std::size_t offset = 0;

    while (offset < byte && offset < text.size()) {
        offset = utf8_next(text, offset);
        ++index;
    }

    return index;
}

/** True for the ASCII characters that separate words; display names compare
    without folding other code points. */
inline bool ascii_space(char character) {
    return character == ' ' || character == '\t' || character == '\n' ||
           character == '\r' || character == '\v' || character == '\f';
}

/** `text` without leading and trailing ASCII spaces. */
inline std::string_view trim_ascii(std::string_view text) {
    while (!text.empty() && ascii_space(text.front())) {
        text.remove_prefix(1);
    }

    while (!text.empty() && ascii_space(text.back())) {
        text.remove_suffix(1);
    }

    return text;
}

/** `character` folded to ASCII lowercase; other code points never fold, which
    keeps display names comparing byte-wise. */
inline char ascii_lower(char character) {
    return character >= 'A' && character <= 'Z'
               ? static_cast<char>(character - 'A' + 'a')
               : character;
}

/** `text` with every ASCII letter folded to lowercase. */
inline std::string ascii_lower(std::string_view text) {
    std::string folded{text};

    for (char &character : folded) {
        character = ascii_lower(character);
    }

    return folded;
}

} // namespace manotete::engine::core
