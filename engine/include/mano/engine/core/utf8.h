#pragma once

#include <cstddef>
#include <cstring>
#include <string_view>

namespace mano::engine::core {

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

} // namespace mano::engine::core
