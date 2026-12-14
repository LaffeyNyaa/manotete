#include <cstdint>
#include <span>
#include <string_view>

#include "manotete/inference/text/tokenizer_state.h"

namespace manotete::inference::text {
bool unicode_cpt_from_utf8(std::string_view text, std::uint64_t *offset,
                           std::uint32_t *out) {
    const std::uint64_t length = text.size();

    if (*offset >= length) {
        *out = 0xFFFDu;
        return false;
    }

    const std::span<const char> cells{text};

    const auto at = [&](std::uint64_t index) {
        return static_cast<std::uint8_t>(
            cells.subspan(static_cast<std::size_t>(index), 1).front());
    };

    const auto first = at(*offset);
    std::uint32_t value = 0;
    std::uint64_t used = 1;

    if (first < 0x80u) {
        value = first;
    } else if ((first & 0xE0u) == 0xC0u) {
        value = static_cast<std::uint32_t>(first & 0x1Fu);
        used = 2;
    } else if ((first & 0xF0u) == 0xE0u) {
        value = static_cast<std::uint32_t>(first & 0x0Fu);
        used = 3;
    } else if ((first & 0xF8u) == 0xF0u) {
        value = static_cast<std::uint32_t>(first & 0x07u);
        used = 4;
    } else {
        *out = 0xFFFDu;
        *offset += 1;
        return false;
    }

    for (std::uint64_t i = 1; i < used; i++) {
        if (*offset + i >= length || (at(*offset + i) & 0xC0u) != 0x80u) {
            *out = 0xFFFDu;
            *offset += 1;
            return false;
        }

        value =
            (value << 6u) | static_cast<std::uint32_t>(at(*offset + i) & 0x3Fu);
    }

    if (used == 2 && value < 0x80u) {
        *out = 0xFFFDu;
        *offset += 1;
        return false;
    }

    if (used == 3 && value < 0x800u) {
        *out = 0xFFFDu;
        *offset += 1;
        return false;
    }

    if (used == 4 && (value < 0x10000u || value > 0x10FFFFu)) {
        *out = 0xFFFDu;
        *offset += 1;
        return false;
    }

    *out = value;
    *offset += used;
    return true;
}

std::uint64_t unicode_cpt_to_utf8(std::uint32_t cpt, char *out) {
    const std::span<char> cells{out, 4};

    if (cpt < 0x80u) {
        cells.front() = static_cast<char>(cpt);
        return 1;
    }

    if (cpt < 0x800u) {
        cells.front() = static_cast<char>(0xC0u | (cpt >> 6u));
        cells.subspan(1, 1).front() = static_cast<char>(0x80u | (cpt & 0x3Fu));
        return 2;
    }

    if (cpt < 0x10000u) {
        cells.front() = static_cast<char>(0xE0u | (cpt >> 12u));

        cells.subspan(1, 1).front() =
            static_cast<char>(0x80u | ((cpt >> 6u) & 0x3Fu));

        cells.subspan(2, 1).front() = static_cast<char>(0x80u | (cpt & 0x3Fu));
        return 3;
    }

    cells.front() = static_cast<char>(0xF0u | (cpt >> 18u));

    cells.subspan(1, 1).front() =
        static_cast<char>(0x80u | ((cpt >> 12u) & 0x3Fu));

    cells.subspan(2, 1).front() =
        static_cast<char>(0x80u | ((cpt >> 6u) & 0x3Fu));

    cells.subspan(3, 1).front() = static_cast<char>(0x80u | (cpt & 0x3Fu));
    return 4;
}

bool unicode_cpt_to_byte(std::uint32_t cpt, std::uint8_t *out) {
    if ((cpt >= 0x21u && cpt <= 0x7Eu) || (cpt >= 0xA1u && cpt <= 0xACu) ||
        (cpt >= 0xAEu && cpt <= 0xFFu)) {
        *out = static_cast<std::uint8_t>(cpt);
        return true;
    }

    if (cpt >= 0x100u && cpt <= 0x120u) {
        *out = static_cast<std::uint8_t>(cpt - 0x100u);
        return true;
    }

    if (cpt == 0x121u) {
        *out = 0x7Fu;
        return true;
    }

    if (cpt >= 0x122u && cpt <= 0x142u) {
        *out = static_cast<std::uint8_t>(0x80u + (cpt - 0x122u));
        return true;
    }

    if (cpt == 0x143u) {
        *out = 0xADu;
        return true;
    }

    return false;
}

std::uint32_t unicode_byte_to_cpt(std::uint8_t byte) {
    if ((byte >= 0x21u && byte <= 0x7Eu) || (byte >= 0xA1u && byte <= 0xACu) ||
        (byte >= 0xAEu && byte <= 0xFFu)) {
        return byte;
    }

    if (byte <= 0x20u) {
        return 0x100u + byte;
    }

    if (byte == 0x7Fu) {
        return 0x121u;
    }

    if (byte <= 0xA0u) {
        return 0x122u + (byte - 0x80u);
    }

    return 0x143u;
}
} // namespace manotete::inference::text
