#include "manotete/engine/core/utf8.h"

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <span>
#include <string_view>

namespace manotete::engine::core {
namespace {
constexpr std::string_view ascii_space_chars = " \t\n\r\v\f";

std::size_t step_view(std::string_view stream) {
    if (stream.empty()) {
        return 1;
    }

    const auto lead = static_cast<unsigned char>(stream.front());
    std::size_t length = 1;

    if (lead >= 0xF0u) {
        length = 4;
    } else if (lead >= 0xE0u) {
        length = 3;
    } else if (lead >= 0xC0u) {
        length = 2;
    }

    const std::string_view tail = stream.substr(1, length - 1);

    if (tail.size() < length - 1) {
        return 1;
    }

    for (const char unit : tail) {
        if ((static_cast<unsigned char>(unit) & 0xC0u) != 0x80u) {
            return 1;
        }
    }

    return length;
}
} // namespace

std::size_t utf8_next(std::string_view text, std::size_t offset) {
    if (offset >= text.size()) {
        return text.size();
    }

    ++offset;

    while (offset < text.size() &&
           (static_cast<unsigned char>(text.at(offset)) & 0xC0u) == 0x80u) {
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
           (static_cast<unsigned char>(text.at(offset)) & 0xC0u) == 0x80u) {
        --offset;
    }

    return offset;
}

std::size_t utf8_step(const char *text) {
    return step_view(std::string_view{text});
}

utf8_codepoint utf8_decode(std::string_view text, std::size_t offset) {
    if (offset >= text.size()) {
        return {};
    }

    const auto lead = static_cast<unsigned char>(text.at(offset));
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
            static_cast<unsigned char>(text.at(offset + index));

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
    std::string_view stream{text};

    while (!stream.empty()) {
        stream = stream.substr(step_view(stream));
        ++count;
    }

    return count;
}

void utf8_prefix(const char *text, std::size_t count, char *out,
                 std::size_t capacity) {
    if (out == nullptr || capacity == 0) {
        return;
    }

    std::span<char> destination{out, capacity};
    destination.front() = '\0';

    if (text == nullptr) {
        return;
    }

    std::size_t written = 0;
    std::size_t index = 0;
    std::string_view stream{text};

    while (index < count && !stream.empty()) {
        const std::size_t step = step_view(stream);

        if (written + step >= capacity) {
            break;
        }

        written += step;
        stream = stream.substr(step);
        ++index;
    }

    const std::string_view source{text, written};

    std::ranges::copy(source, destination.begin());
    destination.subspan(written).front() = '\0';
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
