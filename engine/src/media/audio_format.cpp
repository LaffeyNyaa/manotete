#include "manotete/engine/media/audio_format.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/platform/file.h"

namespace manotete::engine::media {

namespace {

constexpr std::size_t sniff_bytes = 16;

bool starts_with(const std::vector<std::uint8_t> &bytes, std::size_t offset,
                 std::string_view text) {
    if (bytes.size() < offset + text.size()) {
        return false;
    }

    const std::span<const std::uint8_t> window(bytes.data() + offset,
                                               text.size());

    return std::ranges::equal(
        text, window, [](char expected, std::uint8_t actual) {
            return actual == static_cast<std::uint8_t>(expected);
        });
}

/** The extension stays the last resort for a provider that refuses to open the
    URI for sniffing at all. */
audio_format extension_format(const std::string &path) {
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

} // namespace

audio_format detect_audio_format(const std::string &path) {
    std::vector<std::uint8_t> prefix;

    try {
        prefix = platform::file::read_prefix(path, sniff_bytes);
    } catch (const std::exception &) {
        return extension_format(path);
    }

    if (starts_with(prefix, 0U, "RIFF") && starts_with(prefix, 8U, "WAVE")) {
        return audio_format::Wav;
    }

    if (starts_with(prefix, 0U, "OggS")) {
        return audio_format::Ogg;
    }

    if (starts_with(prefix, 0U, "ID3") ||
        (prefix.size() >= 2U && prefix[0] == 0xFFU &&
         (prefix[1] & 0xE0U) == 0xE0U)) {
        return audio_format::Mp3;
    }

    return extension_format(path);
}

} // namespace manotete::engine::media
