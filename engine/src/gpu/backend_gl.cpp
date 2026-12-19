#include <algorithm>
#include <bit>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <ranges>
#include <span>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/backend.h"
#include "manotete/engine/gpu/gl_api.h"
#include "manotete/engine/gpu/gl_capture.h"
#include "manotete/engine/gpu/gl_program_cache.h"
#include "manotete/engine/gpu/shader_cache.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"

#include "shaders_embedded.h"

namespace manotete::engine::gpu {
namespace {
constexpr float clear_color[4] = {0.086f, 0.071f, 0.122f, 1.0f};

constexpr vertex warmup_vertices[4] = {
    {0.0f, 0.0f, 0.0f, 0.0f, {255, 255, 255, 0}, {}, {}, {}},
    {800.0f, 0.0f, 1.0f, 0.0f, {255, 255, 255, 0}, {}, {}, {}},
    {800.0f, 600.0f, 1.0f, 1.0f, {255, 255, 255, 0}, {}, {}, {}},
    {0.0f, 600.0f, 0.0f, 1.0f, {255, 255, 255, 0}, {}, {}, {}}};

constexpr std::uint32_t warmup_indices[6] = {0, 1, 2, 0, 2, 3};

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

struct gl_backend final : public backend {
    ~gl_backend() override {
        gl_detail::capture_surface_release(api, capture);

        if (shader_program != 0) {
            api.delete_program(shader_program);
        }

        if (vertex_uniforms != 0 || fragment_uniforms != 0) {
            api.bind_buffer(gl::uniform_buffer, 0);
        }

        if (vertex_uniforms != 0) {
            api.delete_buffers(1, &vertex_uniforms);
        }

        if (fragment_uniforms != 0) {
            api.delete_buffers(1, &fragment_uniforms);
        }

        if (vertex_buffer != 0 || index_buffer != 0) {
            api.bind_buffer(gl::array_buffer, 0);
            api.bind_buffer(gl::element_array_buffer, 0);
        }

        if (vertex_buffer != 0) {
            api.delete_buffers(1, &vertex_buffer);
        }

        if (index_buffer != 0) {
            api.delete_buffers(1, &index_buffer);
        }

        if (vertex_array != 0) {
            api.bind_vertex_array(0);
            api.delete_vertex_arrays(1, &vertex_array);
        }
    }

    bool create(state &frame_state, SDL_Window *window, bool vsync) override {
        window_handle = window;
        cache = std::make_unique<gl_program_cache>(shader_cache_directory());

        if (!gl::load(api)) {
            return false;
        }

        SDL_GL_SetSwapInterval(vsync ? 1 : 0);

        int max_texture_size = 0;
        api.get_integerv(gl::max_texture_size, &max_texture_size);
        frame_state.max_texture_size = max_texture_size;

        core::log_info(i18n::key::logGlInfo, api.get_string(gl::version),
                       api.get_string(gl::renderer_name), max_texture_size);

        if (!create_geometry()) {
            return false;
        }

        if (!create_uniform_blocks()) {
            return false;
        }

        if (cache_load(frame_state)) {
            return true;
        }

        if (!compile_programs()) {
            return false;
        }

        frame_state.shader_cache_pending = true;
        return true;
    }

    std::uintptr_t texture_create(state &frame_state, texture_format format,
                                  const std::uint8_t *pixels,
                                  std::uint32_t width,
                                  std::uint32_t height) override {
        static_cast<void>(frame_state);
        std::uint32_t texture = 0;
        api.gen_textures(1, &texture);
        api.bind_texture(gl::texture_2d, texture);
        api.pixel_store_i(gl::unpack_alignment, 1);
        api.tex_parameter_i(gl::texture_2d, gl::texture_min_filter, gl::linear);
        api.tex_parameter_i(gl::texture_2d, gl::texture_mag_filter, gl::linear);

        api.tex_parameter_i(gl::texture_2d, gl::texture_wrap_s,
                            gl::clamp_to_edge);

        api.tex_parameter_i(gl::texture_2d, gl::texture_wrap_t,
                            gl::clamp_to_edge);

        api.tex_image_2d(gl::texture_2d, 0,
                         static_cast<int>(internal_format(format)),
                         static_cast<int>(width), static_cast<int>(height), 0,
                         pixel_format(format), gl::unsigned_byte, pixels);

        const std::uint32_t error = api.get_error();

        if (error != gl::no_error) {
            core::log_error(i18n::key::logGlTextureUploadFailed, width, height,
                            error);

            api.delete_textures(1, &texture);
            return 0;
        }

        api.bind_texture(gl::texture_2d, 0);
        return static_cast<std::uintptr_t>(texture);
    }

    void texture_destroy(std::uintptr_t handle) override {
        std::uint32_t texture = static_cast<std::uint32_t>(handle);

        if (texture != 0) {
            api.delete_textures(1, &texture);
        }
    }

    bool texture_update(state &frame_state, std::uintptr_t handle,
                        texture_format format, const texture_rect &region,
                        const std::uint8_t *pixels) override {
        static_cast<void>(frame_state);

        const std::uint32_t texture = static_cast<std::uint32_t>(handle);
        api.bind_texture(gl::texture_2d, texture);
        api.pixel_store_i(gl::unpack_alignment, 1);
        api.pixel_store_i(gl::unpack_row_length, 0);

        api.tex_sub_image_2d(gl::texture_2d, 0, region.x, region.y,
                             static_cast<int>(region.width),
                             static_cast<int>(region.height),
                             pixel_format(format), gl::unsigned_byte, pixels);

        const std::uint32_t error = api.get_error();
        api.bind_texture(gl::texture_2d, 0);

        if (error != gl::no_error) {
            core::log_error(i18n::key::logGlTextureUpdateFailed, region.width,
                            region.height, error);

            return false;
        }

        return true;
    }

    void begin_frame(state &frame_state, pixel_size surface) override {
        use_frame(frame_state, surface);

        api.clear_color(clear_color[0], clear_color[1], clear_color[2],
                        clear_color[3]);

        api.clear(gl::color_buffer_bit);
    }

    void use_frame(state &frame_state, pixel_size surface) override {
        static_cast<void>(frame_state);

        if (capture.frame_bound) {
            api.bind_framebuffer(gl::framebuffer, capture.framebuffer);
            pixel_height = capture.height;
            api.viewport(0, 0, capture.width, capture.height);
            capture.drawn = true;
        } else {
            api.bind_framebuffer(gl::framebuffer, 0);
            pixel_height = surface.height;
            api.viewport(0, 0, surface.width, surface.height);
        }

        api.enable(gl::blend);
        api.blend_func(gl::one, gl::one_minus_src_alpha);
    }

    bool capture_begin(state &frame_state, pixel_size surface) override {
        return gl_detail::capture_surface_begin(api, capture,
                                                frame_state.max_texture_size,
                                                surface.width, surface.height);
    }

    bool capture_frame_begin(state &frame_state) override {
        if (!capture.active || capture.framebuffer == 0) {
            return false;
        }

        capture.frame_bound = true;

        use_frame(frame_state,
                  {.width = capture.width, .height = capture.height});

        api.clear_color(clear_color[0], clear_color[1], clear_color[2],
                        clear_color[3]);

        api.clear(gl::color_buffer_bit);
        return true;
    }

    void capture_frame_end(state &frame_state) override {
        static_cast<void>(frame_state);
        capture.frame_bound = false;
    }

    bool capture_read(state &frame_state, std::vector<std::uint8_t> &pixels,
                      pixel_size &surface) override {
        static_cast<void>(frame_state);

        return gl_detail::capture_surface_read(api, capture, pixels,
                                               surface.width, surface.height);
    }

    void capture_end(state &frame_state) override {
        static_cast<void>(frame_state);

        if (!capture.active) {
            return;
        }

        gl_detail::capture_surface_release(api, capture);
    }

    bool upload_stream(state &frame_state, const void *vertices,
                       std::size_t vertex_bytes, const void *indices,
                       std::size_t index_bytes) override {
        static_cast<void>(frame_state);
        api.bind_buffer(gl::array_buffer, vertex_buffer);

        api.buffer_data(gl::array_buffer,
                        static_cast<std::ptrdiff_t>(vertex_bytes), vertices,
                        gl::stream_draw);

        api.bind_buffer(gl::element_array_buffer, index_buffer);

        api.buffer_data(gl::element_array_buffer,
                        static_cast<std::ptrdiff_t>(index_bytes), indices,
                        gl::stream_draw);

        return true;
    }

    void use_pipeline(state &frame_state, pipeline kind,
                      pixel_size surface) override {
        static_cast<void>(frame_state);
        static_cast<void>(kind);

        if (active_pipeline != pipeline::Ui) {
            api.use_program(shader_program);
            active_pipeline = pipeline::Ui;
        }

        const float screen[4] = {static_cast<float>(surface.width),
                                 static_cast<float>(surface.height), 0.0f,
                                 0.0f};

        api.bind_buffer(gl::uniform_buffer, vertex_uniforms);

        api.buffer_data(gl::uniform_buffer,
                        static_cast<std::ptrdiff_t>(sizeof(screen)), screen,
                        gl::stream_draw);
    }

    void upload_fragment_uniforms() {
        api.bind_buffer(gl::uniform_buffer, fragment_uniforms);

        api.buffer_data(gl::uniform_buffer,
                        static_cast<std::ptrdiff_t>(sizeof(fragment_values)),
                        fragment_values, gl::stream_draw);
    }

    void set_clip(state &frame_state, std::span<const float> rect) override {
        static_cast<void>(frame_state);

        fragment_values[0] = rect[0];

        fragment_values[1] =
            static_cast<float>(pixel_height) - rect[1] - rect[3];

        fragment_values[2] = rect[2];
        fragment_values[3] = rect[3];

        upload_fragment_uniforms();
    }

    void set_text_mode(state &frame_state, bool sdf) override {
        static_cast<void>(frame_state);

        if (text_mode == sdf) {
            return;
        }

        text_mode = sdf;
        fragment_values[4] = sdf ? 1.0f : 0.0f;

        upload_fragment_uniforms();
    }

    void set_crossfade(state &frame_state,
                       std::span<const float> params) override {
        static_cast<void>(frame_state);

        const bool on = params.size() == crossfade_param_count;
        const std::span values(fragment_values);
        const std::span stored = values.subspan(8, crossfade_param_count);

        if (on == crossfade && (!on || std::ranges::equal(params, stored))) {
            return;
        }

        // The block's tail is the blend exactly as its caller composed it, flag
        // and weight included, so turning the path off is one cleared run.
        crossfade = on;

        if (on) {
            std::ranges::copy(params, fragment_values + 8);
        } else {
            std::fill(fragment_values + 8, fragment_values + 28, 0.0f);
        }

        upload_fragment_uniforms();
    }

    void bind_texture(state &frame_state, std::uint32_t slot,
                      std::uintptr_t handle) override {
        static_cast<void>(frame_state);
        api.active_texture(gl::texture0 + slot);
        api.bind_texture(gl::texture_2d, static_cast<std::uint32_t>(handle));
    }

    void draw(state &frame_state, std::size_t first_index,
              std::uint32_t count) override {
        static_cast<void>(frame_state);
        draw_indexed(first_index, count);
    }

    std::uint32_t warmup_steps(state &frame_state) override {
        static_cast<void>(frame_state);
        return 1;
    }

    void warmup_step(state &frame_state, std::uint32_t step) override {
        if (step > 0) {
            return;
        }

        const float clip[4] = {0.0f, 0.0f, 800.0f, 600.0f};

        upload_stream(frame_state, warmup_vertices, sizeof(warmup_vertices),
                      warmup_indices, sizeof(warmup_indices));

        use_pipeline(frame_state, pipeline::Ui, {.width = 800, .height = 600});
        set_clip(frame_state, clip);
        bind_texture(frame_state, 0, 0);
        draw(frame_state, 0, 6);
    }

    bool cache_load(state &frame_state) override {
        static_cast<void>(frame_state);

        if (!cache) {
            return false;
        }

        const std::uint32_t program = cache->load(api);

        if (program == 0) {
            return false;
        }

        shader_program = program;

        core::log_info(i18n::key::logShaderCacheLoaded);
        return true;
    }

    void cache_store(state &frame_state) override {
        static_cast<void>(frame_state);

        if (!cache || shader_program == 0) {
            return;
        }

        cache->store(api, shader_program);
    }

    void present(state &frame_state) override {
        static_cast<void>(frame_state);
        SDL_GL_SwapWindow(window_handle);
    }

    bool create_geometry() {
        api.gen_vertex_arrays(1, &vertex_array);
        api.bind_vertex_array(vertex_array);

        api.gen_buffers(1, &vertex_buffer);
        api.gen_buffers(1, &index_buffer);

        if (vertex_buffer == 0 || index_buffer == 0) {
            core::log_error(i18n::key::logGlUiBuffersFailed);
            return false;
        }

        api.bind_buffer(gl::array_buffer, vertex_buffer);

        api.vertex_attrib_pointer(0, 2, gl::float_type, gl::false_value,
                                  static_cast<int>(sizeof(vertex)), nullptr);

        api.vertex_attrib_pointer(1, 2, gl::float_type, gl::false_value,
                                  static_cast<int>(sizeof(vertex)),
                                  buffer_offset(8));

        api.vertex_attrib_pointer(2, 4, gl::unsigned_byte, gl::true_value,
                                  static_cast<int>(sizeof(vertex)),
                                  buffer_offset(16));

        api.vertex_attrib_pointer(3, 4, gl::float_type, gl::false_value,
                                  static_cast<int>(sizeof(vertex)),
                                  buffer_offset(20));

        api.vertex_attrib_pointer(4, 4, gl::float_type, gl::false_value,
                                  static_cast<int>(sizeof(vertex)),
                                  buffer_offset(36));

        api.vertex_attrib_pointer(5, 1, gl::float_type, gl::false_value,
                                  static_cast<int>(sizeof(vertex)),
                                  buffer_offset(52));

        api.enable_vertex_attrib_array(0);
        api.enable_vertex_attrib_array(1);
        api.enable_vertex_attrib_array(2);
        api.enable_vertex_attrib_array(3);
        api.enable_vertex_attrib_array(4);
        api.enable_vertex_attrib_array(5);
        api.bind_buffer(gl::element_array_buffer, index_buffer);
        return true;
    }

    bool create_uniform_blocks() {
        api.gen_buffers(1, &vertex_uniforms);
        api.gen_buffers(1, &fragment_uniforms);

        if (vertex_uniforms == 0 || fragment_uniforms == 0) {
            core::log_error(i18n::key::logUniformBuffersFailed);
            return false;
        }

        api.bind_buffer_base(gl::uniform_buffer, 0, vertex_uniforms);
        api.bind_buffer_base(gl::uniform_buffer, 1, fragment_uniforms);
        return true;
    }

    void draw_indexed(std::size_t first_index, std::uint32_t count) {
        api.draw_elements(gl::triangles, static_cast<int>(count),
                          gl::unsigned_int,
                          buffer_offset(first_index * sizeof(std::uint32_t)));
    }

    bool compile_programs() {
        shader_program = gl::program_create(
            api, {.vertex = shaders::ui_vert, .fragment = shaders::ui_frag});

        if (shader_program == 0) {
            core::log_error(i18n::key::logGlUiProgramFailed);
            return false;
        }

        std::uint32_t index =
            api.get_uniform_block_index(shader_program, "manotete_vertex_data");

        if (index != 0xFFFFFFFFu) {
            api.uniform_block_binding(shader_program, index, 0);
        }

        index = api.get_uniform_block_index(shader_program,
                                            "manotete_fragment_data");

        if (index != 0xFFFFFFFFu) {
            api.uniform_block_binding(shader_program, index, 1);
        }

        return true;
    }

    gl::functions api{};
    SDL_Window *window_handle = nullptr;

    int pixel_height = 0;

    gl_detail::capture_surface capture;

    /// The fragment block's seven vec4s: the clip rectangle, the text
    /// parameters and the five the cross-fade path reads.
    float fragment_values[28] = {};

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

std::unique_ptr<backend> create_backend() {
    return std::make_unique<gl_backend>();
}
} // namespace manotete::engine::gpu
