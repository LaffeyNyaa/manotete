#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "manotete/inference/text/tokenizer_state.h"

namespace manotete::inference::text {
bool unicode_codec::cpt_from_utf8(std::string_view text, std::uint64_t *offset,
                                  std::uint32_t *out) {
    const std::uint64_t length = text.size();

    if (*offset >= length) {
        *out = 0xFFFDU;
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

    if (first < 0x80U) {
        value = first;
    } else if ((first & 0xE0U) == 0xC0U) {
        value = static_cast<std::uint32_t>(first & 0x1FU);
        used = 2;
    } else if ((first & 0xF0U) == 0xE0U) {
        value = static_cast<std::uint32_t>(first & 0x0FU);
        used = 3;
    } else if ((first & 0xF8U) == 0xF0U) {
        value = static_cast<std::uint32_t>(first & 0x07U);
        used = 4;
    } else {
        *out = 0xFFFDU;
        *offset += 1;
        return false;
    }

    for (std::uint64_t i = 1; i < used; i++) {
        if (*offset + i >= length || (at(*offset + i) & 0xC0U) != 0x80U) {
            *out = 0xFFFDU;
            *offset += 1;
            return false;
        }

        value =
            (value << 6U) | static_cast<std::uint32_t>(at(*offset + i) & 0x3FU);
    }

    if (used == 2 && value < 0x80U) {
        *out = 0xFFFDU;
        *offset += 1;
        return false;
    }

    if (used == 3 && value < 0x800U) {
        *out = 0xFFFDU;
        *offset += 1;
        return false;
    }

    if (used == 4 && (value < 0x10000U || value > 0x10FFFFU)) {
        *out = 0xFFFDU;
        *offset += 1;
        return false;
    }

    *out = value;
    *offset += used;
    return true;
}

std::uint64_t unicode_codec::cpt_to_utf8(std::uint32_t cpt, char *out) {
    const std::span<char> cells{out, 4};

    if (cpt < 0x80U) {
        cells.front() = static_cast<char>(cpt);
        return 1;
    }

    if (cpt < 0x800U) {
        cells.front() = static_cast<char>(0xC0U | (cpt >> 6U));
        cells.subspan(1, 1).front() = static_cast<char>(0x80U | (cpt & 0x3FU));
        return 2;
    }

    if (cpt < 0x10000U) {
        cells.front() = static_cast<char>(0xE0U | (cpt >> 12U));

        cells.subspan(1, 1).front() =
            static_cast<char>(0x80U | ((cpt >> 6U) & 0x3FU));

        cells.subspan(2, 1).front() = static_cast<char>(0x80U | (cpt & 0x3FU));
        return 3;
    }

    cells.front() = static_cast<char>(0xF0U | (cpt >> 18U));

    cells.subspan(1, 1).front() =
        static_cast<char>(0x80U | ((cpt >> 12U) & 0x3FU));

    cells.subspan(2, 1).front() =
        static_cast<char>(0x80U | ((cpt >> 6U) & 0x3FU));

    cells.subspan(3, 1).front() = static_cast<char>(0x80U | (cpt & 0x3FU));
    return 4;
}

bool unicode_codec::cpt_to_byte(std::uint32_t cpt, std::uint8_t *out) {
    if ((cpt >= 0x21U && cpt <= 0x7EU) || (cpt >= 0xA1U && cpt <= 0xACU) ||
        (cpt >= 0xAEU && cpt <= 0xFFU)) {
        *out = static_cast<std::uint8_t>(cpt);
        return true;
    }

    if (cpt >= 0x100U && cpt <= 0x120U) {
        *out = static_cast<std::uint8_t>(cpt - 0x100U);
        return true;
    }

    if (cpt == 0x121U) {
        *out = 0x7FU;
        return true;
    }

    if (cpt >= 0x122U && cpt <= 0x142U) {
        *out = static_cast<std::uint8_t>(0x80U + (cpt - 0x122U));
        return true;
    }

    if (cpt == 0x143U) {
        *out = 0xADU;
        return true;
    }

    return false;
}

std::uint32_t unicode_byte_to_cpt(std::uint8_t byte) {
    if ((byte >= 0x21U && byte <= 0x7EU) || (byte >= 0xA1U && byte <= 0xACU) ||
        (byte >= 0xAEU && byte <= 0xFFU)) {
        return byte;
    }

    if (byte <= 0x20U) {
        return 0x100U + byte;
    }

    if (byte == 0x7FU) {
        return 0x121U;
    }

    if (byte <= 0xA0U) {
        return 0x122U + (byte - 0x80U);
    }

    return 0x143U;
}
} // namespace manotete::inference::text
