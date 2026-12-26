#include "manotete/engine/gpu/gl_capture_resources.h"

#include <cstdint>

#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/gl_api.h"
#include "manotete/engine/gpu/gl_capture.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::gpu::detail {
void gl_capture_resources::log_create_failed(int pixel_width,
                                             int pixel_height) {
    core::log_error(i18n::key::logTextureCreateNull,
                    static_cast<unsigned>(pixel_width),
                    static_cast<unsigned>(pixel_height));
}

bool gl_capture_resources::create_texture(gl::functions &api,
                                          gl_detail::capture_surface &surface,
                                          int pixel_width, int pixel_height) {
    api.gen_textures(1, &surface.texture);

    if (surface.texture == 0) {
        log_create_failed(pixel_width, pixel_height);
        return false;
    }

    api.bind_texture(gl::texture_2d, surface.texture);
    api.pixel_store_i(gl::unpack_alignment, 1);
    api.tex_parameter_i(gl::texture_2d, gl::texture_min_filter, gl::linear);
    api.tex_parameter_i(gl::texture_2d, gl::texture_mag_filter, gl::linear);

    api.tex_image_2d(gl::texture_2d, 0, static_cast<int>(gl::rgba8),
                     pixel_width, pixel_height, 0, gl::rgba, gl::unsigned_byte,
                     nullptr);

    const std::uint32_t error = api.get_error();
    api.bind_texture(gl::texture_2d, 0);

    if (error == gl::no_error) {
        return true;
    }

    core::log_error(i18n::key::logGlTextureUploadFailed,
                    static_cast<unsigned>(pixel_width),
                    static_cast<unsigned>(pixel_height), error);

    return false;
}

bool gl_capture_resources::create_target(gl::functions &api,
                                         gl_detail::capture_surface &surface,
                                         int pixel_width, int pixel_height) {
    api.gen_framebuffers(1, &surface.framebuffer);

    if (surface.framebuffer == 0) {
        log_create_failed(pixel_width, pixel_height);
        return false;
    }

    api.bind_framebuffer(gl::framebuffer, surface.framebuffer);

    api.framebuffer_texture_2d(gl::framebuffer, gl::color_attachment0,
                               gl::texture_2d, surface.texture, 0);

    const std::uint32_t status = api.check_framebuffer_status(gl::framebuffer);

    api.bind_framebuffer(gl::framebuffer, 0);

    if (status == gl::framebuffer_complete) {
        return true;
    }

    core::log_error(i18n::key::logGlTextureUploadFailed,
                    static_cast<unsigned>(pixel_width),
                    static_cast<unsigned>(pixel_height), status);

    return false;
}
} // namespace manotete::engine::gpu::detail
