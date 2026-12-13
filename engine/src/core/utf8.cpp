#include "manotete/engine/core/utf8.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string_view>

namespace manotete::engine::core {
namespace {
constexpr std::string_view ascii_space_chars = " \t\n\r\v\f";
} // namespace

std::size_t utf8_next(std::string_view text, std::size_t offset) {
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

std::size_t utf8_previous(std::string_view text, std::size_t offset) {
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

std::size_t utf8_step(const char *text) {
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

utf8_codepoint utf8_decode(std::string_view text, std::size_t offset) {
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
        return {.code = U'\uFFFD', .length = 1};
    }

    if (offset + length > text.size()) {
        return {.code = U'\uFFFD', .length = 1};
    }

    for (std::size_t index = 1; index < length; ++index) {
        const auto continuation =
            static_cast<unsigned char>(text[offset + index]);

        if ((continuation & 0xC0u) != 0x80u) {
            return {.code = U'\uFFFD', .length = 1};
        }

        code = (code << 6u) | (continuation & 0x3Fu);
    }

    char32_t minimum = 0x10000u;

    if (length == 2) {
        minimum = 0x80u;
    } else if (length == 3) {
        minimum = 0x800u;
    }

    if ((length > 1 && code < minimum) || code > 0x10FFFFu ||
        (code >= 0xD800u && code <= 0xDFFFu)) {
        return {.code = U'\uFFFD', .length = 1};
    }

    return {.code = code, .length = length};
}

std::size_t utf8_count(const char *text) {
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

void utf8_prefix(const char *text, std::size_t count, char *out,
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

std::size_t utf8_byte_at(std::string_view text, std::size_t index) {
    std::size_t offset = 0;

    while (index > 0 && offset < text.size()) {
        offset = utf8_next(text, offset);
        --index;
    }

    return offset;
}

std::size_t utf8_codepoints_before(std::string_view text, std::size_t byte) {
    std::size_t index = 0;
    std::size_t offset = 0;

    while (offset < byte && offset < text.size()) {
        offset = utf8_next(text, offset);
        ++index;
    }

    return index;
}

bool ascii_space(char character) {
    return character == ' ' || character == '\t' || character == '\n' ||
           character == '\r' || character == '\v' || character == '\f';
}

std::string_view trim_ascii(std::string_view text) {
    const std::size_t begin = text.find_first_not_of(ascii_space_chars);

    if (begin == std::string_view::npos) {
        return text.substr(text.size());
    }

    const std::size_t end = text.find_last_not_of(ascii_space_chars);

    return text.substr(begin, end - begin + 1);
}

char ascii_lower(char character) {
    return character >= 'A' && character <= 'Z'
               ? static_cast<char>(character - 'A' + 'a')
               : character;
}

std::string ascii_lower(std::string_view text) {
    std::string folded{text};

    std::ranges::transform(folded, folded.begin(), [](char character) {
        return ascii_lower(character);
    });

    return folded;
}
} // namespace manotete::engine::core
