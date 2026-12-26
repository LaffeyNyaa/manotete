#include "manotete/engine/media/image.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#define STBI_NO_STDIO
#include <SDL3/SDL.h>
#include <stb_image.h>
#include <stb_image_resize2.h>
#include <webp/decode.h>
#include <webp/encode.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/image_resizer.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::media {
namespace {
bool is_webp(const core::const_byte_span bytes) {
    if (bytes.size() < 12) {
        return false;
    }

    return std::memcmp(bytes.data(), "RIFF", 4) == 0 &&
           std::memcmp(bytes.subspan(8).data(), "WEBP", 4) == 0;
}

/// Views opaque byte storage as the unsigned bytes both decoders expect.
[[nodiscard]] const std::uint8_t *decoder_view(core::const_byte_span bytes) {
    // The span keeps the caller's storage opaque; only the element type
    // changes here.
    // NOLINTNEXTLINE(bugprone-bitwise-pointer-cast)
    return std::bit_cast<const std::uint8_t *>(bytes.data());
}

/// Decodes either supported encoder into RGBA; failure is a missing value
/// rather than a half-filled output object.
std::optional<image> decode_memory(const core::const_byte_span bytes) {
    if (bytes.empty() || bytes.size() > static_cast<std::size_t>(
                                            std::numeric_limits<int>::max())) {
        return std::nullopt;
    }

    image out;

    if (is_webp(bytes)) {
        int width = 0;
        int height = 0;

        const auto *const raw = decoder_view(bytes);

        const std::unique_ptr<std::uint8_t, void (*)(void *)> pixels(
            WebPDecodeRGBA(raw, bytes.size(), &width, &height), WebPFree);

        if (pixels == nullptr || width <= 0 || height <= 0) {
            return std::nullopt;
        }

        const std::size_t count = static_cast<std::size_t>(width) *
                                  static_cast<std::size_t>(height) * 4;

        const std::span<const std::uint8_t> view{pixels.get(), count};

        out.pixels.assign(view.begin(), view.end());
        out.width = width;
        out.height = height;
        return out;
    }

    int width = 0;
    int height = 0;
    int channels = 0;

    const auto *const raw = decoder_view(bytes);

    const std::unique_ptr<stbi_uc, void (*)(void *)> pixels(
        stbi_load_from_memory(raw, static_cast<int>(bytes.size()), &width,
                              &height, &channels, STBI_rgb_alpha),
        stbi_image_free);

    if (pixels == nullptr || width <= 0 || height <= 0) {
        return std::nullopt;
    }

    const std::size_t count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;

    const std::span<const std::uint8_t> view{pixels.get(), count};

    out.pixels.assign(view.begin(), view.end());
    out.width = width;
    out.height = height;
    return out;
}
} // namespace

std::optional<image> image::load(const std::string &path) {
    std::size_t size = 0;

    const std::unique_ptr<void, void (*)(void *)> data(
        SDL_LoadFile(path.c_str(), &size), SDL_free);

    if (data == nullptr) {
        core::log_warning(i18n::key::logImageFileReadFailed, path);
        return std::nullopt;
    }

    const std::span<const std::uint8_t> raw{
        static_cast<const std::uint8_t *>(data.get()), size};

    std::optional<image> result = decode_memory(std::as_bytes(raw));

    if (!result) {
        core::log_warning(i18n::key::logImageDecodeFailed, path);
    }

    return result;
}

std::optional<image> image::decode(const std::uint8_t *data, std::size_t size) {
    return decode_memory(std::as_bytes(std::span{data, size}));
}

bool image::save_webp(const std::string &path, float quality) const {
    if (pixels.empty() || width <= 0 || height <= 0) {
        return false;
    }

    std::uint8_t *encoded = nullptr;

    const std::size_t size = WebPEncodeRGBA(pixels.data(), width, height,
                                            width * 4, quality, &encoded);

    const std::unique_ptr<std::uint8_t, void (*)(void *)> buffer(encoded,
                                                                 WebPFree);

    if (size == 0 || buffer == nullptr) {
        return false;
    }

    return platform::file::file_io::write(path, buffer.get(), size);
}

bool image::scale_to_fit(int max_long_edge) {
    if (max_long_edge <= 0 || pixels.empty()) {
        return false;
    }

    const int long_edge = std::max(width, height);

    if (long_edge <= max_long_edge) {
        return true;
    }

    const float scale =
        static_cast<float>(max_long_edge) / static_cast<float>(long_edge);

    const int scaled_width =
        SDL_max(1, static_cast<int>(std::lround(width * scale)));

    const int scaled_height =
        SDL_max(1, static_cast<int>(std::lround(height * scale)));

    return detail::image_resizer::resize(
        *this, {.width = scaled_width, .height = scaled_height});
}

bool image::scale_to_square(int size) {
    if (size <= 0 || pixels.empty()) {
        return false;
    }

    return detail::image_resizer::resize(*this,
                                         {.width = size, .height = size});
}

void image::premultiply_alpha() {
    for (std::size_t i = 0; i + 3 < pixels.size(); i += 4) {
        const std::uint32_t alpha = pixels.at(i + 3);

        pixels.at(i) =
            static_cast<std::uint8_t>(((pixels.at(i) * alpha) + 127U) / 255U);

        pixels.at(i + 1) = static_cast<std::uint8_t>(
            ((pixels.at(i + 1) * alpha) + 127U) / 255U);

        pixels.at(i + 2) = static_cast<std::uint8_t>(
            ((pixels.at(i + 2) * alpha) + 127U) / 255U);
    }
}
} // namespace manotete::engine::media
