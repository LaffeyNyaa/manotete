#include "manotete/engine/core/utf8.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <span>
#include <string>
#include <string_view>

#include <utf8.h>

namespace manotete::engine::core {
namespace {
constexpr std::string_view ascii_space_chars = " \t\n\r\v\f";

/// Byte length promised by the lead byte alone; a sequence whose tail is
/// missing or broken falls back to one byte so a caller still advances.
std::size_t step_view(std::string_view stream) {
    if (stream.empty()) {
        return 1;
    }

    const auto lead = static_cast<unsigned char>(stream.front());
    std::size_t length = 1;

    if (lead >= 0xF0U) {
        length = 4;
    } else if (lead >= 0xE0U) {
        length = 3;
    } else if (lead >= 0xC0U) {
        length = 2;
    }

    if (stream.size() < length) {
        return 1;
    }

    for (std::size_t index = 1; index < length; ++index) {
        if (!::utf8::internal::is_trail(stream.at(index))) {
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
           ::utf8::internal::is_trail(text.at(offset))) {
        ++offset;
    }

    return offset;
}

std::size_t utf8_previous(std::string_view text, std::size_t offset) {
    if (offset == 0) {
        return 0;
    }

    --offset;

    while (offset > 0 && ::utf8::internal::is_trail(text.at(offset))) {
        --offset;
    }

    return offset;
}

std::size_t utf8_step(std::string_view text) { return step_view(text); }

utf8_codepoint utf8_decode(std::string_view text, std::size_t offset) {
    if (offset >= text.size()) {
        return {};
    }

    auto cursor = text.begin() + static_cast<std::ptrdiff_t>(offset);
    const auto start = cursor;

    try {
        const char32_t code = ::utf8::next(cursor, text.end());

        return {
            .code = code,
            .length = static_cast<std::size_t>(cursor - start),
        };
    } catch (const ::utf8::exception &) {
        return {.code = U'\uFFFD', .length = 1};
    }
}

void utf8::utf8_append(std::string &text, char32_t code) {
    const bool surrogate = code >= 0xD800U && code <= 0xDFFFU;

    if (surrogate || code > 0x10FFFFU) {
        code = U'\uFFFD';
    }

    ::utf8::unchecked::append(code, std::back_inserter(text));
}

std::size_t utf8_count(std::string_view text) {
    std::size_t count = 0;
    std::string_view stream = text;

    while (!stream.empty()) {
        stream = stream.substr(step_view(stream));
        ++count;
    }

    return count;
}

void utf8::utf8_prefix(std::string_view text, std::size_t count, char *out,
                       std::size_t capacity) {
    if (out == nullptr || capacity == 0) {
        return;
    }

    std::span<char> destination{out, capacity};
    destination.front() = '\0';

    std::size_t written = 0;
    std::size_t index = 0;
    std::string_view stream = text;

    while (index < count && !stream.empty()) {
        const std::size_t step = step_view(stream);

        if (written + step >= capacity) {
            break;
        }

        written += step;
        stream = stream.substr(step);
        ++index;
    }

    const std::string_view source = text.substr(0, written);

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

std::string sanitize_display_text(std::string_view text) {
    std::string cleaned;
    cleaned.reserve(text.size());

    std::size_t offset = 0;

    while (offset < text.size()) {
        const utf8_codepoint point = utf8_decode(text, offset);
        const std::size_t step = point.length == 0 ? 1 : point.length;
        const char32_t code = point.code;

        const bool replace = (code < 0x20U && code != '\t' && code != '\n') ||
                             code == 0x7FU || (code >= 0x80U && code <= 0x9FU);

        const bool drop = (code >= 0x200BU && code <= 0x200FU) ||
                          (code >= 0x202AU && code <= 0x202EU) ||
                          (code >= 0x2060U && code <= 0x2064U) ||
                          code == 0xFEFFU;

        if (replace) {
            cleaned.push_back('?');
        } else if (!drop) {
            cleaned.append(text.substr(offset, step));
        }

        offset += step;
    }

    return cleaned;
}

std::string ascii_lower(std::string_view text) {
    std::string folded{text};

    std::ranges::transform(folded, folded.begin(), [](char character) {
        return ascii_lower(character);
    });

    return folded;
}
} // namespace manotete::engine::core
