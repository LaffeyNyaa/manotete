#include "manotete/engine/media/image.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <ranges>
#include <span>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#include <SDL3/SDL.h>
#include <stb_image.h>
#include <webp/decode.h>
#include <webp/encode.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::media {
namespace {
struct sdl_file_free {
    void operator()(void *data) const { SDL_free(data); }
};

struct webp_buffer_free {
    void operator()(std::uint8_t *pixels) const { WebPFree(pixels); }
};

struct stbi_buffer_free {
    void operator()(stbi_uc *pixels) const { stbi_image_free(pixels); }
};

bool is_webp(const core::const_byte_span bytes) {
    if (bytes.size() < 12) {
        return false;
    }

    return std::memcmp(bytes.data(), "RIFF", 4) == 0 &&
           std::memcmp(bytes.subspan(8).data(), "WEBP", 4) == 0;
}

/** Views opaque byte storage as the unsigned bytes both decoders expect. */
[[nodiscard]] const std::uint8_t *decoder_view(core::const_byte_span bytes) {
    // The span keeps the caller's storage opaque; only the element type
    // changes here.
    // NOLINTNEXTLINE(bugprone-bitwise-pointer-cast)
    return std::bit_cast<const std::uint8_t *>(bytes.data());
}

/** Decodes either supported encoder into RGBA; failure is a missing value
    rather than a half-filled output object. */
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

        const std::unique_ptr<std::uint8_t, webp_buffer_free> pixels(
            WebPDecodeRGBA(raw, bytes.size(), &width, &height));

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

    const std::unique_ptr<stbi_uc, stbi_buffer_free> pixels(
        stbi_load_from_memory(raw, static_cast<int>(bytes.size()), &width,
                              &height, &channels, STBI_rgb_alpha));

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

/** A pixel area's width and height; one POD because four bare ints in a row
    let a caller hand width where height belongs. */
struct image_extent {
    int width = 0;
    int height = 0;
};

std::vector<std::uint8_t> resize_pixels(const std::vector<std::uint8_t> &source,
                                        const image_extent &source_extent,
                                        const image_extent &target_extent) {
    const int source_width = source_extent.width;
    const int source_height = source_extent.height;
    const int target_width = target_extent.width;
    const int target_height = target_extent.height;

    std::vector<std::uint8_t> target(static_cast<std::size_t>(target_width) *
                                     static_cast<std::size_t>(target_height) *
                                     4);

    const float scale_x =
        static_cast<float>(source_width) / static_cast<float>(target_width);

    const float scale_y =
        static_cast<float>(source_height) / static_cast<float>(target_height);

    const std::size_t source_stride =
        static_cast<std::size_t>(source_width) * 4U;

    const std::size_t target_stride =
        static_cast<std::size_t>(target_width) * 4U;

    const std::span<std::uint8_t> surface{target};

    for (int y = 0; y < target_height; ++y) {
        const float source_y =
            ((static_cast<float>(y) + 0.5F) * scale_y) - 0.5F;

        const int y0 = static_cast<int>(std::floor(source_y));
        const float fy = source_y - static_cast<float>(y0);

        const std::size_t top_row =
            static_cast<std::size_t>(SDL_clamp(y0, 0, source_height - 1)) *
            source_stride;

        const std::size_t bottom_row =
            static_cast<std::size_t>(SDL_clamp(y0 + 1, 0, source_height - 1)) *
            source_stride;

        for (int x = 0; x < target_width; ++x) {
            const float source_x =
                ((static_cast<float>(x) + 0.5F) * scale_x) - 0.5F;

            const int x0 = static_cast<int>(std::floor(source_x));
            const float fx = source_x - static_cast<float>(x0);

            const std::size_t left =
                static_cast<std::size_t>(SDL_clamp(x0, 0, source_width - 1)) *
                4U;

            const std::size_t right = static_cast<std::size_t>(SDL_clamp(
                                          x0 + 1, 0, source_width - 1)) *
                                      4U;

            const std::array<std::size_t, 4> offsets = {
                top_row + left,
                top_row + right,
                bottom_row + left,
                bottom_row + right,
            };

            const std::array<float, 4> weights = {
                (1.0F - fx) * (1.0F - fy),
                fx * (1.0F - fy),
                (1.0F - fx) * fy,
                fx * fy,
            };

            const std::size_t slot =
                (static_cast<std::size_t>(y) * target_stride) +
                (static_cast<std::size_t>(x) * 4U);

            const std::span<std::uint8_t> destination =
                surface.subspan(slot, 4);

            std::array<std::uint8_t, 4> texel{};

            for (int channel = 0; channel < 4; ++channel) {
                float value = 0.0F;

                for (int sample = 0; sample < 4; ++sample) {
                    value += static_cast<float>(
                                 source.at(offsets.at(sample) +
                                           static_cast<std::size_t>(channel))) *
                             weights.at(sample);
                }

                texel.at(channel) =
                    static_cast<std::uint8_t>(SDL_clamp(value, 0.0F, 255.0F));
            }

            std::ranges::copy(texel, destination.begin());
        }
    }

    return target;
}

bool resize(image &target, int width, int height) {
    if (target.pixels.empty()) {
        return false;
    }

    if (width == target.width && height == target.height) {
        return true;
    }

    std::vector<std::uint8_t> resized = resize_pixels(
        target.pixels, {.width = target.width, .height = target.height},
        {.width = width, .height = height});

    target.pixels = std::move(resized);
    target.width = width;
    target.height = height;
    return true;
}
} // namespace

std::optional<image> image::load(const std::string &path) {
    std::size_t size = 0;

    const std::unique_ptr<void, sdl_file_free> data(
        SDL_LoadFile(path.c_str(), &size));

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

    const std::unique_ptr<std::uint8_t, webp_buffer_free> buffer(encoded);

    if (size == 0 || buffer == nullptr) {
        return false;
    }

    return platform::file::write(path, buffer.get(), size);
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

    return resize(*this,
                  SDL_max(1, static_cast<int>(std::lround(width * scale))),
                  SDL_max(1, static_cast<int>(std::lround(height * scale))));
}

bool image::scale_to_square(int size) {
    if (size <= 0 || pixels.empty()) {
        return false;
    }

    return resize(*this, size, size);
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
