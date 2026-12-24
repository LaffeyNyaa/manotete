#include "manotete/engine/media/audio_format.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::media {
namespace {
constexpr std::size_t sniff_bytes = 16;

struct format_helpers {
    static bool starts_with(const core::const_byte_span bytes,
                            std::size_t offset, std::string_view text) {
        if (bytes.size() < offset + text.size()) {
            return false;
        }

        const core::const_byte_span window = bytes.subspan(offset, text.size());

        return std::ranges::equal(
            text, window, [](char expected, std::byte actual) {
                return actual == static_cast<std::byte>(expected);
            });
    }

    /// The extension stays the last resort for a provider that refuses to open
    /// the URI for sniffing at all.
    static audio_format extension_format(const std::string &path) {
        if (platform::file::has_extension(path, "wav")) {
            return audio_format::Wav;
        }

        if (platform::file::has_extension(path, "mp3")) {
            return audio_format::Mp3;
        }

        if (platform::file::has_extension(path, "ogg")) {
            return audio_format::Ogg;
        }

        return audio_format::Unknown;
    }
};
} // namespace

audio_format audio_format_probe::detect(const std::string &path) {
    std::vector<std::uint8_t> prefix;

    try {
        prefix = platform::file::file_io::read_prefix(path, sniff_bytes);
    } catch (const std::exception &) {
        return format_helpers::extension_format(path);
    }

    const core::const_byte_span head = std::as_bytes(std::span{prefix});

    if (format_helpers::starts_with(head, 0U, "RIFF") &&
        format_helpers::starts_with(head, 8U, "WAVE")) {
        return audio_format::Wav;
    }

    if (format_helpers::starts_with(head, 0U, "OggS")) {
        return audio_format::Ogg;
    }

    if (format_helpers::starts_with(head, 0U, "ID3") ||
        (prefix.size() >= 2U && prefix.at(0) == 0xFFU &&
         (prefix.at(1) & 0xE0U) == 0xE0U)) {
        return audio_format::Mp3;
    }

    return format_helpers::extension_format(path);
}
} // namespace manotete::engine::media
