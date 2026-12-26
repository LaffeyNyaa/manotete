#include "manotete/engine/gpu/gl_backend.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <ranges>
#include <span>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/backend.h"
#include "manotete/engine/gpu/gl_api.h"
#include "manotete/engine/gpu/gl_capture.h"
#include "manotete/engine/gpu/gl_program_cache.h"
#include "manotete/engine/gpu/shader_cache.h"
#include "manotete/engine/i18n/locale.h"

#include "shaders_embedded.h"

namespace manotete::engine::gpu::detail {
namespace {
constexpr std::array<float, 4> clear_color = {0.086F, 0.071F, 0.122F, 1.0F};

constexpr std::array<vertex, 4> warmup_vertices = {{
    {.x = 0.0F,
     .y = 0.0F,
     .u = 0.0F,
     .v = 0.0F,
     .rgba = {255, 255, 255, 0},
     .shape = {},
     .radii = {},
     .stroke = 0.0F},
    {.x = 800.0F,
     .y = 0.0F,
     .u = 1.0F,
     .v = 0.0F,
     .rgba = {255, 255, 255, 0},
     .shape = {},
     .radii = {},
     .stroke = 0.0F},
    {.x = 800.0F,
     .y = 600.0F,
     .u = 1.0F,
     .v = 1.0F,
     .rgba = {255, 255, 255, 0},
     .shape = {},
     .radii = {},
     .stroke = 0.0F},
    {.x = 0.0F,
     .y = 600.0F,
     .u = 0.0F,
     .v = 1.0F,
     .rgba = {255, 255, 255, 0},
     .shape = {},
     .radii = {},
     .stroke = 0.0F},
}};

constexpr std::array<std::uint32_t, 6> warmup_indices = {0, 1, 2, 0, 2, 3};

std::uint32_t internal_format(texture_format format) {
    return format == texture_format::R8 ? gl::r8 : gl::rgba8;
}

std::uint32_t pixel_format(texture_format format) {
    return format == texture_format::R8 ? gl::red : gl::rgba;
}

/// A byte offset inside a bound buffer: the GL entry points name it as a
/// pointer, so an integer offset becomes one through a bit-preserving cast.
const void *buffer_offset(std::uintptr_t bytes) {
    return std::bit_cast<const void *>(bytes);
}
} // namespace

struct gl_backend::impl {
    gl::functions api{};
    SDL_Window *window_handle = nullptr;

    int max_texture_size = 0;

    int pixel_height = 0;

    gl_detail::capture_surface capture;

    /// The fragment block's seven vec4s: the clip rectangle, the text
    /// parameters and the five the cross-fade path reads.
    std::array<float, 28> fragment_values = {};

    bool text_mode = false;

    bool crossfade = false;

    std::uint32_t vertex_array = 0;
    std::uint32_t vertex_buffer = 0;
    std::uint32_t index_buffer = 0;
    std::uint32_t vertex_uniforms = 0;
    std::uint32_t fragment_uniforms = 0;

    std::uint32_t shader_program = 0;
    pipeline active_pipeline = pipeline::None;

    std::unique_ptr<gl_program_cache> cache;
};

gl_backend::gl_backend() : impl_(std::make_unique<impl>()) {}

gl_backend::~gl_backend() {
    impl_->capture.release(impl_->api);

    if (impl_->shader_program != 0) {
        impl_->api.delete_program(impl_->shader_program);
    }

    if (impl_->vertex_uniforms != 0 || impl_->fragment_uniforms != 0) {
        impl_->api.bind_buffer(gl::uniform_buffer, 0);
    }

    if (impl_->vertex_uniforms != 0) {
        impl_->api.delete_buffers(1, &impl_->vertex_uniforms);
    }

    if (impl_->fragment_uniforms != 0) {
        impl_->api.delete_buffers(1, &impl_->fragment_uniforms);
    }

    if (impl_->vertex_buffer != 0 || impl_->index_buffer != 0) {
        impl_->api.bind_buffer(gl::array_buffer, 0);
        impl_->api.bind_buffer(gl::element_array_buffer, 0);
    }

    if (impl_->vertex_buffer != 0) {
        impl_->api.delete_buffers(1, &impl_->vertex_buffer);
    }

    if (impl_->index_buffer != 0) {
        impl_->api.delete_buffers(1, &impl_->index_buffer);
    }

    if (impl_->vertex_array != 0) {
        impl_->api.bind_vertex_array(0);
        impl_->api.delete_vertex_arrays(1, &impl_->vertex_array);
    }
}

backend_capabilities gl_backend::create(SDL_Window *window, bool vsync) {
    impl_->window_handle = window;
    impl_->cache = std::make_unique<gl_program_cache>(shader_cache_directory());

    if (!gl::load(impl_->api)) {
        return {};
    }

    SDL_GL_SetSwapInterval(vsync ? 1 : 0);

    impl_->api.get_integerv(gl::max_texture_size, &impl_->max_texture_size);

    core::log_info(i18n::key::logGlInfo, impl_->api.get_string(gl::version),
                   impl_->api.get_string(gl::renderer_name),
                   impl_->max_texture_size);

    if (!create_geometry()) {
        return {};
    }

    if (!create_uniform_blocks()) {
        return {};
    }

    if (cache_load()) {
        return {.created = true,
                .max_texture_size = impl_->max_texture_size,
                .shader_cache_pending = false};
    }

    if (!compile_programs()) {
        return {};
    }

    return {.created = true,
            .max_texture_size = impl_->max_texture_size,
            .shader_cache_pending = true};
}

std::uintptr_t gl_backend::texture_create(texture_format format,
                                          const std::uint8_t *pixels,
                                          std::uint32_t width,
                                          std::uint32_t height) {
    std::uint32_t texture = 0;
    impl_->api.gen_textures(1, &texture);
    impl_->api.bind_texture(gl::texture_2d, texture);
    impl_->api.pixel_store_i(gl::unpack_alignment, 1);

    impl_->api.tex_parameter_i(gl::texture_2d, gl::texture_min_filter,
                               gl::linear);

    impl_->api.tex_parameter_i(gl::texture_2d, gl::texture_mag_filter,
                               gl::linear);

    impl_->api.tex_parameter_i(gl::texture_2d, gl::texture_wrap_s,
                               gl::clamp_to_edge);

    impl_->api.tex_parameter_i(gl::texture_2d, gl::texture_wrap_t,
                               gl::clamp_to_edge);

    impl_->api.tex_image_2d(gl::texture_2d, 0,
                            static_cast<int>(internal_format(format)),
                            static_cast<int>(width), static_cast<int>(height),
                            0, pixel_format(format), gl::unsigned_byte, pixels);

    const std::uint32_t error = impl_->api.get_error();

    if (error != gl::no_error) {
        core::log_error(i18n::key::logGlTextureUploadFailed, width, height,
                        error);

        impl_->api.delete_textures(1, &texture);
        return 0;
    }

    impl_->api.bind_texture(gl::texture_2d, 0);
    return static_cast<std::uintptr_t>(texture);
}

void gl_backend::texture_destroy(std::uintptr_t handle) {
    const auto texture = static_cast<std::uint32_t>(handle);

    if (texture != 0) {
        impl_->api.delete_textures(1, &texture);
    }
}

bool gl_backend::texture_update(std::uintptr_t handle, texture_format format,
                                const texture_rect &region,
                                const std::uint8_t *pixels) {

    const auto texture = static_cast<std::uint32_t>(handle);
    impl_->api.bind_texture(gl::texture_2d, texture);
    impl_->api.pixel_store_i(gl::unpack_alignment, 1);
    impl_->api.pixel_store_i(gl::unpack_row_length, 0);

    impl_->api.tex_sub_image_2d(
        gl::texture_2d, 0, region.x, region.y, static_cast<int>(region.width),
        static_cast<int>(region.height), pixel_format(format),
        gl::unsigned_byte, pixels);

    const std::uint32_t error = impl_->api.get_error();
    impl_->api.bind_texture(gl::texture_2d, 0);

    if (error != gl::no_error) {
        core::log_error(i18n::key::logGlTextureUpdateFailed, region.width,
                        region.height, error);

        return false;
    }

    return true;
}

void gl_backend::begin_frame(pixel_size surface) {
    use_frame(surface);

    const auto &[red, green, blue, alpha] = clear_color;

    impl_->api.clear_color(red, green, blue, alpha);

    impl_->api.clear(gl::color_buffer_bit);
}

void gl_backend::use_frame(pixel_size surface) {

    if (impl_->capture.frame_bound) {
        impl_->api.bind_framebuffer(gl::framebuffer,
                                    impl_->capture.framebuffer);

        impl_->pixel_height = impl_->capture.height;
        impl_->api.viewport(0, 0, impl_->capture.width, impl_->capture.height);
        impl_->capture.drawn = true;
    } else {
        impl_->api.bind_framebuffer(gl::framebuffer, 0);
        impl_->pixel_height = surface.height;
        impl_->api.viewport(0, 0, surface.width, surface.height);
    }

    impl_->api.enable(gl::blend);
    impl_->api.blend_func(gl::one, gl::one_minus_src_alpha);
}

bool gl_backend::capture_begin(pixel_size surface) {
    return impl_->capture.begin(impl_->api,
                                {.max_texture_size = impl_->max_texture_size,
                                 .width = surface.width,
                                 .height = surface.height});
}

bool gl_backend::capture_frame_begin() {
    if (!impl_->capture.active || impl_->capture.framebuffer == 0) {
        return false;
    }

    impl_->capture.frame_bound = true;

    use_frame({.width = impl_->capture.width, .height = impl_->capture.height});

    const auto &[red, green, blue, alpha] = clear_color;

    impl_->api.clear_color(red, green, blue, alpha);

    impl_->api.clear(gl::color_buffer_bit);
    return true;
}

void gl_backend::capture_frame_end() { impl_->capture.frame_bound = false; }

bool gl_backend::capture_read(std::vector<std::uint8_t> &pixels,
                              pixel_size &surface) {
    return impl_->capture.read(impl_->api, pixels, surface);
}

void gl_backend::capture_end() {

    if (!impl_->capture.active) {
        return;
    }

    impl_->capture.release(impl_->api);
}

bool gl_backend::upload_stream(const void *vertices, std::size_t vertex_bytes,
                               const void *indices, std::size_t index_bytes) {
    impl_->api.bind_buffer(gl::array_buffer, impl_->vertex_buffer);

    impl_->api.buffer_data(gl::array_buffer,
                           static_cast<std::ptrdiff_t>(vertex_bytes), vertices,
                           gl::stream_draw);

    impl_->api.bind_buffer(gl::element_array_buffer, impl_->index_buffer);

    impl_->api.buffer_data(gl::element_array_buffer,
                           static_cast<std::ptrdiff_t>(index_bytes), indices,
                           gl::stream_draw);

    return true;
}

void gl_backend::use_pipeline(pipeline kind, pixel_size surface) {
    static_cast<void>(kind);

    if (impl_->active_pipeline != pipeline::Ui) {
        impl_->api.use_program(impl_->shader_program);
        impl_->active_pipeline = pipeline::Ui;
    }

    const std::array<float, 4> screen = {static_cast<float>(surface.width),
                                         static_cast<float>(surface.height),
                                         0.0F, 0.0F};

    impl_->api.bind_buffer(gl::uniform_buffer, impl_->vertex_uniforms);

    impl_->api.buffer_data(gl::uniform_buffer,
                           static_cast<std::ptrdiff_t>(sizeof(screen)),
                           screen.data(), gl::stream_draw);
}

void gl_backend::upload_fragment_uniforms() {
    impl_->api.bind_buffer(gl::uniform_buffer, impl_->fragment_uniforms);

    impl_->api.buffer_data(
        gl::uniform_buffer,
        static_cast<std::ptrdiff_t>(sizeof(impl_->fragment_values)),
        impl_->fragment_values.data(), gl::stream_draw);
}

void gl_backend::set_clip(std::span<const float> rect) {

    std::array<float, 4> clip = {};
    std::ranges::copy(rect | std::views::take(4), clip.begin());

    clip.at(1) =
        static_cast<float>(impl_->pixel_height) - clip.at(1) - clip.at(3);

    std::ranges::copy(clip, impl_->fragment_values.begin());

    upload_fragment_uniforms();
}

void gl_backend::set_text_mode(bool sdf) {

    if (impl_->text_mode == sdf) {
        return;
    }

    impl_->text_mode = sdf;
    impl_->fragment_values.at(4) = sdf ? 1.0F : 0.0F;

    upload_fragment_uniforms();
}

void gl_backend::set_crossfade(std::span<const float> params) {

    const bool on = params.size() == crossfade_param_count;
    const std::span values(impl_->fragment_values);
    const std::span stored = values.subspan(8, crossfade_param_count);

    if (on == impl_->crossfade && (!on || std::ranges::equal(params, stored))) {
        return;
    }

    // The block's tail is the blend exactly as its caller composed it, flag
    // and weight included, so turning the path off is one cleared run.
    impl_->crossfade = on;

    if (on) {
        std::ranges::copy(params, impl_->fragment_values.begin() + 8);
    } else {
        std::fill(impl_->fragment_values.begin() + 8,
                  impl_->fragment_values.end(), 0.0F);
    }

    upload_fragment_uniforms();
}

void gl_backend::bind_texture(const texture_binding &binding) {
    impl_->api.active_texture(gl::texture0 + binding.slot);

    impl_->api.bind_texture(gl::texture_2d,
                            static_cast<std::uint32_t>(binding.handle));
}

void gl_backend::draw(std::size_t first_index, std::uint32_t count) {
    draw_indexed(first_index, count);
}

std::uint32_t gl_backend::warmup_steps() const { return 1; }

void gl_backend::warmup_step(std::uint32_t step) {
    if (step > 0) {
        return;
    }

    const std::array<float, 4> clip = {0.0F, 0.0F, 800.0F, 600.0F};

    upload_stream(warmup_vertices.data(), sizeof(warmup_vertices),
                  warmup_indices.data(), sizeof(warmup_indices));

    use_pipeline(pipeline::Ui, {.width = 800, .height = 600});
    set_clip(clip);
    bind_texture({.slot = 0, .handle = 0});
    draw(0, 6);
}

bool gl_backend::cache_load() {

    if (!impl_->cache) {
        return false;
    }

    const std::uint32_t program = impl_->cache->load(impl_->api);

    if (program == 0) {
        return false;
    }

    impl_->shader_program = program;

    core::log_info(i18n::key::logShaderCacheLoaded);
    return true;
}

void gl_backend::cache_store() {

    if (!impl_->cache || impl_->shader_program == 0) {
        return;
    }

    impl_->cache->store(impl_->api, impl_->shader_program);
}

void gl_backend::present() { SDL_GL_SwapWindow(impl_->window_handle); }

bool gl_backend::create_geometry() {
    impl_->api.gen_vertex_arrays(1, &impl_->vertex_array);
    impl_->api.bind_vertex_array(impl_->vertex_array);

    impl_->api.gen_buffers(1, &impl_->vertex_buffer);
    impl_->api.gen_buffers(1, &impl_->index_buffer);

    if (impl_->vertex_buffer == 0 || impl_->index_buffer == 0) {
        core::log_error(i18n::key::logGlUiBuffersFailed);
        return false;
    }

    impl_->api.bind_buffer(gl::array_buffer, impl_->vertex_buffer);

    impl_->api.vertex_attrib_pointer(0, 2, gl::float_type, gl::false_value,
                                     static_cast<int>(sizeof(vertex)), nullptr);

    impl_->api.vertex_attrib_pointer(1, 2, gl::float_type, gl::false_value,
                                     static_cast<int>(sizeof(vertex)),
                                     buffer_offset(8));

    impl_->api.vertex_attrib_pointer(2, 4, gl::unsigned_byte, gl::true_value,
                                     static_cast<int>(sizeof(vertex)),
                                     buffer_offset(16));

    impl_->api.vertex_attrib_pointer(3, 4, gl::float_type, gl::false_value,
                                     static_cast<int>(sizeof(vertex)),
                                     buffer_offset(20));

    impl_->api.vertex_attrib_pointer(4, 4, gl::float_type, gl::false_value,
                                     static_cast<int>(sizeof(vertex)),
                                     buffer_offset(36));

    impl_->api.vertex_attrib_pointer(5, 1, gl::float_type, gl::false_value,
                                     static_cast<int>(sizeof(vertex)),
                                     buffer_offset(52));

    impl_->api.enable_vertex_attrib_array(0);
    impl_->api.enable_vertex_attrib_array(1);
    impl_->api.enable_vertex_attrib_array(2);
    impl_->api.enable_vertex_attrib_array(3);
    impl_->api.enable_vertex_attrib_array(4);
    impl_->api.enable_vertex_attrib_array(5);
    impl_->api.bind_buffer(gl::element_array_buffer, impl_->index_buffer);
    return true;
}

bool gl_backend::create_uniform_blocks() {
    impl_->api.gen_buffers(1, &impl_->vertex_uniforms);
    impl_->api.gen_buffers(1, &impl_->fragment_uniforms);

    if (impl_->vertex_uniforms == 0 || impl_->fragment_uniforms == 0) {
        core::log_error(i18n::key::logUniformBuffersFailed);
        return false;
    }

    impl_->api.bind_buffer_base(gl::uniform_buffer, 0, impl_->vertex_uniforms);

    impl_->api.bind_buffer_base(gl::uniform_buffer, 1,
                                impl_->fragment_uniforms);

    return true;
}

void gl_backend::draw_indexed(std::size_t first_index,
                              std::uint32_t count) const {
    impl_->api.draw_elements(
        gl::triangles, static_cast<int>(count), gl::unsigned_int,
        buffer_offset(first_index * sizeof(std::uint32_t)));
}

bool gl_backend::compile_programs() {
    impl_->shader_program = gl::program_create(
        impl_->api, {.vertex = shaders::ui_vert, .fragment = shaders::ui_frag});

    if (impl_->shader_program == 0) {
        core::log_error(i18n::key::logGlUiProgramFailed);
        return false;
    }

    std::uint32_t index = impl_->api.get_uniform_block_index(
        impl_->shader_program, "manotete_vertex_data");

    if (index != 0xFFFFFFFFU) {
        impl_->api.uniform_block_binding(impl_->shader_program, index, 0);
    }

    index = impl_->api.get_uniform_block_index(impl_->shader_program,
                                               "manotete_fragment_data");

    if (index != 0xFFFFFFFFU) {
        impl_->api.uniform_block_binding(impl_->shader_program, index, 1);
    }

    return true;
}
} // namespace manotete::engine::gpu::detail
