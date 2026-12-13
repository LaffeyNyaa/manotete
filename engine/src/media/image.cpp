#include "manotete/engine/media/image.h"

#include <algorithm>
#include <array>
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

bool is_webp(const std::uint8_t *data, std::size_t size) {
    if (size < 12) {
        return false;
    }

    const std::span<const std::uint8_t> bytes{data, size};

    return std::memcmp(bytes.data(), "RIFF", 4) == 0 &&
           std::memcmp(bytes.subspan(8).data(), "WEBP", 4) == 0;
}

bool decode_memory(const std::uint8_t *data, std::size_t size, image &out) {
    out.pixels.clear();
    out.width = 0;
    out.height = 0;

    if (data == nullptr || size == 0u ||
        size > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return false;
    }

    if (is_webp(data, size)) {
        int width = 0;
        int height = 0;

        const std::unique_ptr<std::uint8_t, webp_buffer_free> pixels(
            WebPDecodeRGBA(data, size, &width, &height));

        if (pixels == nullptr || width <= 0 || height <= 0) {
            return false;
        }

        const std::size_t count = static_cast<std::size_t>(width) *
                                  static_cast<std::size_t>(height) * 4;

        const std::span<const std::uint8_t> view{pixels.get(), count};

        out.pixels.assign(view.begin(), view.end());
        out.width = width;
        out.height = height;
        return true;
    }

    int width = 0;
    int height = 0;
    int channels = 0;

    const std::unique_ptr<stbi_uc, stbi_buffer_free> pixels(
        stbi_load_from_memory(data, static_cast<int>(size), &width, &height,
                              &channels, STBI_rgb_alpha));

    if (pixels == nullptr || width <= 0 || height <= 0) {
        return false;
    }

    const std::size_t count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;

    const std::span<const std::uint8_t> view{pixels.get(), count};

    out.pixels.assign(view.begin(), view.end());
    out.width = width;
    out.height = height;
    return true;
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
        static_cast<std::size_t>(source_width) * 4u;

    const std::size_t target_stride =
        static_cast<std::size_t>(target_width) * 4u;

    const std::span<std::uint8_t> surface{target};

    for (int y = 0; y < target_height; ++y) {
        const float source_y =
            ((static_cast<float>(y) + 0.5f) * scale_y) - 0.5f;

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
                ((static_cast<float>(x) + 0.5f) * scale_x) - 0.5f;

            const int x0 = static_cast<int>(std::floor(source_x));
            const float fx = source_x - static_cast<float>(x0);

            const std::size_t left =
                static_cast<std::size_t>(SDL_clamp(x0, 0, source_width - 1)) *
                4u;

            const std::size_t right = static_cast<std::size_t>(SDL_clamp(
                                          x0 + 1, 0, source_width - 1)) *
                                      4u;

            const std::array<std::size_t, 4> offsets = {
                top_row + left,
                top_row + right,
                bottom_row + left,
                bottom_row + right,
            };

            const std::array<float, 4> weights = {
                (1.0f - fx) * (1.0f - fy),
                fx * (1.0f - fy),
                (1.0f - fx) * fy,
                fx * fy,
            };

            const std::size_t slot =
                (static_cast<std::size_t>(y) * target_stride) +
                (static_cast<std::size_t>(x) * 4u);

            const std::span<std::uint8_t> destination =
                surface.subspan(slot, 4);

            std::array<std::uint8_t, 4> texel{};

            for (int channel = 0; channel < 4; ++channel) {
                float value = 0.0f;

                for (int sample = 0; sample < 4; ++sample) {
                    value += static_cast<float>(
                                 source.at(offsets.at(sample) +
                                           static_cast<std::size_t>(channel))) *
                             weights.at(sample);
                }

                texel.at(channel) =
                    static_cast<std::uint8_t>(SDL_clamp(value, 0.0f, 255.0f));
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
        core::log_warning(i18n::key::logImageFileReadFailed, path.c_str());
        return std::nullopt;
    }

    image result;

    const bool decoded = decode_memory(
        static_cast<const std::uint8_t *>(data.get()), size, result);

    if (!decoded) {
        core::log_warning(i18n::key::logImageDecodeFailed, path.c_str());
        return std::nullopt;
    }

    return result;
}

std::optional<image> image::decode(const std::uint8_t *data, std::size_t size) {
    image result;

    if (!decode_memory(data, size, result)) {
        return std::nullopt;
    }

    return result;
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
            static_cast<std::uint8_t>(((pixels.at(i) * alpha) + 127u) / 255u);

        pixels.at(i + 1) = static_cast<std::uint8_t>(
            ((pixels.at(i + 1) * alpha) + 127u) / 255u);

        pixels.at(i + 2) = static_cast<std::uint8_t>(
            ((pixels.at(i + 2) * alpha) + 127u) / 255u);
    }
}
} // namespace manotete::engine::media
