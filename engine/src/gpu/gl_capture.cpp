#include "manotete/engine/gpu/gl_capture.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/gl_api.h"
#include "manotete/engine/gpu/gl_capture_resources.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::gpu {
namespace {
constexpr int max_capture_dimension = 8192;

void flip_rows(std::span<std::uint8_t> data, int height,
               std::size_t row_bytes) {
    for (int row = 0; row < height / 2; ++row) {
        const auto top =
            data.begin() + static_cast<std::ptrdiff_t>(
                               static_cast<std::size_t>(row) * row_bytes);

        const auto bottom =
            data.begin() +
            static_cast<std::ptrdiff_t>(
                static_cast<std::size_t>(height - 1 - row) * row_bytes);

        std::swap_ranges(top, top + static_cast<std::ptrdiff_t>(row_bytes),
                         bottom);
    }
}
} // namespace

bool capture_surface::begin(gl::functions &api,
                            const capture_request &request) {
    auto &surface = *this;

    if (request.width <= 0 || request.height <= 0) {
        return false;
    }

    int limit = max_capture_dimension;

    if (request.max_texture_size > 0) {
        limit = std::min(limit, request.max_texture_size);
    }

    if (request.width > limit || request.height > limit) {
        core::log_error(i18n::key::logTextureExceedsMax,
                        static_cast<unsigned>(request.width),
                        static_cast<unsigned>(request.height), limit);

        return false;
    }

    release(api);

    surface.width = request.width;
    surface.height = request.height;

    if (!gl_capture_resources::create_texture(api, surface, request.width,
                                              request.height)) {
        release(api);
        return false;
    }

    if (!gl_capture_resources::create_target(api, surface, request.width,
                                             request.height)) {
        release(api);
        return false;
    }

    surface.active = true;
    surface.frame_bound = false;
    surface.drawn = false;
    return true;
}

void capture_surface::release(gl::functions &api) {
    auto &surface = *this;

    if (surface.framebuffer != 0) {
        api.bind_framebuffer(gl::framebuffer, 0);
        api.delete_framebuffers(1, &surface.framebuffer);
        surface.framebuffer = 0;
    }

    if (surface.texture != 0) {
        api.delete_textures(1, &surface.texture);
        surface.texture = 0;
    }

    surface.width = 0;
    surface.height = 0;
    surface.active = false;
    surface.frame_bound = false;
    surface.drawn = false;
}

bool capture_surface::read(gl::functions &api,
                           std::vector<std::uint8_t> &pixels,
                           pixel_size &reported) {
    auto &surface = *this;

    if (!surface.active || !surface.drawn || surface.framebuffer == 0 ||
        surface.texture == 0) {
        return false;
    }

    const std::size_t row_bytes = static_cast<std::size_t>(surface.width) * 4U;

    pixels.resize(row_bytes * static_cast<std::size_t>(surface.height));

    api.bind_framebuffer(gl::framebuffer, surface.framebuffer);
    api.pixel_store_i(gl::pack_alignment, 1);

    api.read_pixels(0, 0, surface.width, surface.height, gl::rgba,
                    gl::unsigned_byte, pixels.data());

    const std::uint32_t error = api.get_error();

    api.pixel_store_i(gl::pack_alignment, 4);
    api.bind_framebuffer(gl::framebuffer, 0);

    if (error != gl::no_error) {
        core::log_error(i18n::key::logGlTextureUpdateFailed,
                        static_cast<unsigned>(surface.width),
                        static_cast<unsigned>(surface.height), error);

        return false;
    }

    // glReadPixels returns rows bottom-up, but video export expects the
    // top-left origin the interface is laid out in.
    flip_rows(pixels, surface.height, row_bytes);

    reported.width = surface.width;
    reported.height = surface.height;
    return true;
}
} // namespace manotete::engine::gpu
