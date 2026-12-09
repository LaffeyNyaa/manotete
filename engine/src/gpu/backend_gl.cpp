#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/backend.h"
#include "manotete/engine/gpu/gl_api.h"
#include "manotete/engine/gpu/shader_cache.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"

#include "shaders_embedded.h"

namespace manotete::engine::gpu {

namespace {

constexpr const char *shader_cache_format = "manoteteglsl2";

constexpr int max_capture_dimension = 8192;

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

} // namespace

class gl_backend final : public backend {
  public:
    ~gl_backend() override {
        release_capture();

        if (program_ != 0) {
            gl_.delete_program(program_);
        }

        if (vertex_uniforms_ != 0 || fragment_uniforms_ != 0) {
            gl_.bind_buffer(gl::uniform_buffer, 0);
        }

        if (vertex_uniforms_ != 0) {
            gl_.delete_buffers(1, &vertex_uniforms_);
        }

        if (fragment_uniforms_ != 0) {
            gl_.delete_buffers(1, &fragment_uniforms_);
        }

        if (vertex_buffer_ != 0 || index_buffer_ != 0) {
            gl_.bind_buffer(gl::array_buffer, 0);
            gl_.bind_buffer(gl::element_array_buffer, 0);
        }

        if (vertex_buffer_ != 0) {
            gl_.delete_buffers(1, &vertex_buffer_);
        }

        if (index_buffer_ != 0) {
            gl_.delete_buffers(1, &index_buffer_);
        }

        if (vertex_array_ != 0) {
            gl_.bind_vertex_array(0);
            gl_.delete_vertex_arrays(1, &vertex_array_);
        }
    }

    bool create(state &frame_state, SDL_Window *window, bool vsync) override {
        window_ = window;
        cache_directory_ = shader_cache_directory();

        if (!gl::load(gl_)) {
            return false;
        }

        SDL_GL_SetSwapInterval(vsync ? 1 : 0);

        int max_texture_size = 0;
        gl_.get_integerv(gl::max_texture_size, &max_texture_size);
        frame_state.max_texture_size = max_texture_size;

        core::log_info(i18n::key::logGlInfo, gl_.get_string(gl::version),
                       gl_.get_string(gl::renderer_name), max_texture_size);

        gl_.gen_vertex_arrays(1, &vertex_array_);
        gl_.bind_vertex_array(vertex_array_);

        gl_.gen_buffers(1, &vertex_buffer_);
        gl_.gen_buffers(1, &index_buffer_);

        if (vertex_buffer_ == 0 || index_buffer_ == 0) {
            core::log_error(i18n::key::logGlUiBuffersFailed);

            return false;
        }

        gl_.bind_buffer(gl::array_buffer, vertex_buffer_);

        gl_.vertex_attrib_pointer(0, 2, gl::float_type, gl::false_value,
                                  static_cast<int>(sizeof(vertex)), nullptr);

        gl_.vertex_attrib_pointer(1, 2, gl::float_type, gl::false_value,
                                  static_cast<int>(sizeof(vertex)),
                                  reinterpret_cast<const void *>(8));

        gl_.vertex_attrib_pointer(2, 4, gl::unsigned_byte, gl::true_value,
                                  static_cast<int>(sizeof(vertex)),
                                  reinterpret_cast<const void *>(16));

        gl_.vertex_attrib_pointer(3, 4, gl::float_type, gl::false_value,
                                  static_cast<int>(sizeof(vertex)),
                                  reinterpret_cast<const void *>(20));

        gl_.vertex_attrib_pointer(4, 4, gl::float_type, gl::false_value,
                                  static_cast<int>(sizeof(vertex)),
                                  reinterpret_cast<const void *>(36));

        gl_.vertex_attrib_pointer(5, 1, gl::float_type, gl::false_value,
                                  static_cast<int>(sizeof(vertex)),
                                  reinterpret_cast<const void *>(52));

        gl_.enable_vertex_attrib_array(0);
        gl_.enable_vertex_attrib_array(1);
        gl_.enable_vertex_attrib_array(2);
        gl_.enable_vertex_attrib_array(3);
        gl_.enable_vertex_attrib_array(4);
        gl_.enable_vertex_attrib_array(5);
        gl_.bind_buffer(gl::element_array_buffer, index_buffer_);

        gl_.gen_buffers(1, &vertex_uniforms_);
        gl_.gen_buffers(1, &fragment_uniforms_);

        if (vertex_uniforms_ == 0 || fragment_uniforms_ == 0) {
            core::log_error(i18n::key::logUniformBuffersFailed);

            return false;
        }

        gl_.bind_buffer_base(gl::uniform_buffer, 0, vertex_uniforms_);
        gl_.bind_buffer_base(gl::uniform_buffer, 1, fragment_uniforms_);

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
        gl_.gen_textures(1, &texture);
        gl_.bind_texture(gl::texture_2d, texture);
        gl_.pixel_store_i(gl::unpack_alignment, 1);
        gl_.tex_parameter_i(gl::texture_2d, gl::texture_min_filter, gl::linear);
        gl_.tex_parameter_i(gl::texture_2d, gl::texture_mag_filter, gl::linear);

        gl_.tex_parameter_i(gl::texture_2d, gl::texture_wrap_s,
                            gl::clamp_to_edge);

        gl_.tex_parameter_i(gl::texture_2d, gl::texture_wrap_t,
                            gl::clamp_to_edge);

        gl_.tex_image_2d(gl::texture_2d, 0,
                         static_cast<int>(internal_format(format)),
                         static_cast<int>(width), static_cast<int>(height), 0,
                         pixel_format(format), gl::unsigned_byte, pixels);

        const std::uint32_t error = gl_.get_error();

        if (error != gl::no_error) {
            core::log_error(i18n::key::logGlTextureUploadFailed, width, height,
                            error);

            gl_.delete_textures(1, &texture);
            return 0;
        }

        gl_.bind_texture(gl::texture_2d, 0);
        return static_cast<std::uintptr_t>(texture);
    }

    void texture_destroy(std::uintptr_t handle) override {
        std::uint32_t texture = static_cast<std::uint32_t>(handle);

        if (texture != 0) {
            gl_.delete_textures(1, &texture);
        }
    }

    bool texture_update(state &frame_state, std::uintptr_t handle,
                        texture_format format, int x, int y,
                        std::uint32_t width, std::uint32_t height,
                        const std::uint8_t *pixels) override {
        static_cast<void>(frame_state);

        const std::uint32_t texture = static_cast<std::uint32_t>(handle);
        gl_.bind_texture(gl::texture_2d, texture);
        gl_.pixel_store_i(gl::unpack_alignment, 1);
        gl_.pixel_store_i(gl::unpack_row_length, 0);

        gl_.tex_sub_image_2d(gl::texture_2d, 0, x, y, static_cast<int>(width),
                             static_cast<int>(height), pixel_format(format),
                             gl::unsigned_byte, pixels);

        const std::uint32_t error = gl_.get_error();
        gl_.bind_texture(gl::texture_2d, 0);

        if (error != gl::no_error) {
            core::log_error(i18n::key::logGlTextureUpdateFailed, width, height,
                            error);

            return false;
        }

        return true;
    }

    void begin_frame(state &frame_state, int pixel_width,
                     int pixel_height) override {
        use_frame(frame_state, pixel_width, pixel_height);

        gl_.clear_color(clear_color[0], clear_color[1], clear_color[2],
                        clear_color[3]);

        gl_.clear(gl::color_buffer_bit);
    }

    void use_frame(state &frame_state, int pixel_width,
                   int pixel_height) override {
        static_cast<void>(frame_state);

        if (capture_frame_active_) {
            gl_.bind_framebuffer(gl::framebuffer, capture_framebuffer_);
            pixel_height_ = capture_height_;
            gl_.viewport(0, 0, capture_width_, capture_height_);
            capture_drawn_ = true;
        } else {
            gl_.bind_framebuffer(gl::framebuffer, 0);
            pixel_height_ = pixel_height;
            gl_.viewport(0, 0, pixel_width, pixel_height);
        }

        gl_.enable(gl::blend);
        gl_.blend_func(gl::one, gl::one_minus_src_alpha);
    }

    bool capture_begin(state &frame_state, int pixel_width,
                       int pixel_height) override {
        if (pixel_width <= 0 || pixel_height <= 0) {
            return false;
        }

        int limit = max_capture_dimension;

        if (frame_state.max_texture_size > 0) {
            limit = std::min(limit, frame_state.max_texture_size);
        }

        if (pixel_width > limit || pixel_height > limit) {
            core::log_error(i18n::key::logTextureExceedsMax,
                            static_cast<unsigned>(pixel_width),
                            static_cast<unsigned>(pixel_height), limit);

            return false;
        }

        release_capture();

        capture_width_ = pixel_width;
        capture_height_ = pixel_height;

        gl_.gen_textures(1, &capture_texture_);

        if (capture_texture_ == 0) {
            core::log_error(i18n::key::logTextureCreateNull,
                            static_cast<unsigned>(pixel_width),
                            static_cast<unsigned>(pixel_height));

            release_capture();
            return false;
        }

        gl_.bind_texture(gl::texture_2d, capture_texture_);
        gl_.pixel_store_i(gl::unpack_alignment, 1);
        gl_.tex_parameter_i(gl::texture_2d, gl::texture_min_filter, gl::linear);
        gl_.tex_parameter_i(gl::texture_2d, gl::texture_mag_filter, gl::linear);

        gl_.tex_image_2d(gl::texture_2d, 0, static_cast<int>(gl::rgba8),
                         pixel_width, pixel_height, 0, gl::rgba,
                         gl::unsigned_byte, nullptr);

        const std::uint32_t texture_error = gl_.get_error();
        gl_.bind_texture(gl::texture_2d, 0);

        if (texture_error != gl::no_error) {
            core::log_error(i18n::key::logGlTextureUploadFailed,
                            static_cast<unsigned>(pixel_width),
                            static_cast<unsigned>(pixel_height), texture_error);

            release_capture();
            return false;
        }

        gl_.gen_framebuffers(1, &capture_framebuffer_);

        if (capture_framebuffer_ == 0) {
            core::log_error(i18n::key::logTextureCreateNull,
                            static_cast<unsigned>(pixel_width),
                            static_cast<unsigned>(pixel_height));

            release_capture();
            return false;
        }

        gl_.bind_framebuffer(gl::framebuffer, capture_framebuffer_);

        gl_.framebuffer_texture_2d(gl::framebuffer, gl::color_attachment0,
                                   gl::texture_2d, capture_texture_, 0);

        const std::uint32_t status =
            gl_.check_framebuffer_status(gl::framebuffer);

        gl_.bind_framebuffer(gl::framebuffer, 0);

        if (status != gl::framebuffer_complete) {
            core::log_error(i18n::key::logGlTextureUploadFailed,
                            static_cast<unsigned>(pixel_width),
                            static_cast<unsigned>(pixel_height), status);

            release_capture();
            return false;
        }

        capture_active_ = true;
        capture_frame_active_ = false;
        capture_drawn_ = false;
        return true;
    }

    bool capture_frame_begin(state &frame_state) override {
        if (!capture_active_ || capture_framebuffer_ == 0) {
            return false;
        }

        capture_frame_active_ = true;
        use_frame(frame_state, capture_width_, capture_height_);

        gl_.clear_color(clear_color[0], clear_color[1], clear_color[2],
                        clear_color[3]);

        gl_.clear(gl::color_buffer_bit);
        return true;
    }

    void capture_frame_end(state &frame_state) override {
        static_cast<void>(frame_state);
        capture_frame_active_ = false;
    }

    bool capture_read(state &frame_state, std::vector<std::uint8_t> &pixels,
                      int &width, int &height) override {
        static_cast<void>(frame_state);

        if (!capture_active_ || !capture_drawn_ || capture_framebuffer_ == 0 ||
            capture_texture_ == 0) {
            return false;
        }

        const std::size_t row_bytes =
            static_cast<std::size_t>(capture_width_) * 4u;

        pixels.resize(row_bytes * static_cast<std::size_t>(capture_height_));

        gl_.bind_framebuffer(gl::framebuffer, capture_framebuffer_);
        gl_.pixel_store_i(gl::pack_alignment, 1);

        gl_.read_pixels(0, 0, capture_width_, capture_height_, gl::rgba,
                        gl::unsigned_byte, pixels.data());

        const std::uint32_t error = gl_.get_error();

        gl_.pixel_store_i(gl::pack_alignment, 4);
        gl_.bind_framebuffer(gl::framebuffer, 0);

        if (error != gl::no_error) {
            core::log_error(i18n::key::logGlTextureUpdateFailed,
                            static_cast<unsigned>(capture_width_),
                            static_cast<unsigned>(capture_height_), error);

            return false;
        }

        // glReadPixels returns rows bottom-up, but video export expects the
        // top-left origin the interface is laid out in.
        for (int row = 0; row < capture_height_ / 2; ++row) {
            std::uint8_t *top =
                pixels.data() + static_cast<std::size_t>(row) * row_bytes;

            std::uint8_t *bottom =
                pixels.data() +
                static_cast<std::size_t>(capture_height_ - 1 - row) * row_bytes;

            std::swap_ranges(top, top + row_bytes, bottom);
        }

        width = capture_width_;
        height = capture_height_;
        return true;
    }

    void capture_end(state &frame_state) override {
        static_cast<void>(frame_state);

        if (!capture_active_) {
            return;
        }

        release_capture();
    }

    bool upload_stream(state &frame_state, const void *vertices,
                       std::size_t vertex_bytes, const void *indices,
                       std::size_t index_bytes) override {
        static_cast<void>(frame_state);
        gl_.bind_buffer(gl::array_buffer, vertex_buffer_);

        gl_.buffer_data(gl::array_buffer,
                        static_cast<std::ptrdiff_t>(vertex_bytes), vertices,
                        gl::stream_draw);

        gl_.bind_buffer(gl::element_array_buffer, index_buffer_);

        gl_.buffer_data(gl::element_array_buffer,
                        static_cast<std::ptrdiff_t>(index_bytes), indices,
                        gl::stream_draw);

        return true;
    }

    void use_pipeline(state &frame_state, pipeline kind, int width,
                      int height) override {
        static_cast<void>(frame_state);
        static_cast<void>(kind);

        if (pipeline_ != pipeline::Ui) {
            gl_.use_program(program_);
            pipeline_ = pipeline::Ui;
        }

        const float screen[4] = {static_cast<float>(width),
                                 static_cast<float>(height), 0.0f, 0.0f};

        gl_.bind_buffer(gl::uniform_buffer, vertex_uniforms_);

        gl_.buffer_data(gl::uniform_buffer,
                        static_cast<std::ptrdiff_t>(sizeof(screen)), screen,
                        gl::stream_draw);
    }

    void upload_fragment_uniforms() {
        gl_.bind_buffer(gl::uniform_buffer, fragment_uniforms_);

        gl_.buffer_data(gl::uniform_buffer,
                        static_cast<std::ptrdiff_t>(sizeof(fragment_values_)),
                        fragment_values_, gl::stream_draw);
    }

    void set_clip(state &frame_state, const float rect[4]) override {
        static_cast<void>(frame_state);

        fragment_values_[0] = rect[0];

        fragment_values_[1] =
            static_cast<float>(pixel_height_) - rect[1] - rect[3];

        fragment_values_[2] = rect[2];
        fragment_values_[3] = rect[3];

        upload_fragment_uniforms();
    }

    void set_text_mode(state &frame_state, bool sdf) override {
        static_cast<void>(frame_state);

        if (text_mode_ == sdf) {
            return;
        }

        text_mode_ = sdf;
        fragment_values_[4] = sdf ? 1.0f : 0.0f;

        upload_fragment_uniforms();
    }

    void bind_texture(state &frame_state, std::uint32_t slot,
                      std::uintptr_t handle) override {
        static_cast<void>(frame_state);
        gl_.active_texture(gl::texture0 + slot);
        gl_.bind_texture(gl::texture_2d, static_cast<std::uint32_t>(handle));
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

        use_pipeline(frame_state, pipeline::Ui, 800, 600);
        set_clip(frame_state, clip);
        bind_texture(frame_state, 0, 0);
        draw(frame_state, 0, 6);
    }

    bool cache_load(state &frame_state) override {
        static_cast<void>(frame_state);

        if (cache_directory_.empty()) {
            return false;
        }

        const std::uint64_t fingerprint = this->fingerprint();

        const std::string meta_path =
            platform::file::join(cache_directory_, "program.meta");

        std::string meta;

        try {
            meta = platform::file::read_text(meta_path);
        } catch (const std::runtime_error &) {
            return false;
        }

        std::uint64_t stored_fingerprint = 0;
        unsigned int format = 0;
        int length = 0;

        if (std::sscanf(
                meta.c_str(),
                (std::string(shader_cache_format) + " %" SCNx64 " %u %d")
                    .c_str(),
                &stored_fingerprint, &format, &length) != 3 ||
            stored_fingerprint != fingerprint || length <= 0) {
            return false;
        }

        std::vector<std::uint8_t> binary;

        try {
            binary = platform::file::read(
                platform::file::join(cache_directory_, "program.bin"));
        } catch (const std::runtime_error &) {
            return false;
        }

        if (binary.size() != static_cast<std::size_t>(length)) {
            return false;
        }

        const std::uint32_t program = gl_.create_program();

        if (program == 0) {
            return false;
        }

        gl_.program_binary(program, format, binary.data(), length);

        int status = 0;
        gl_.get_program_iv(program, gl::link_status, &status);

        if (status == 0) {
            gl_.delete_program(program);
            return false;
        }

        program_ = program;

        core::log_info(i18n::key::logShaderCacheLoaded);
        return true;
    }

    void cache_store(state &frame_state) override {
        static_cast<void>(frame_state);

        if (cache_directory_.empty() || program_ == 0) {
            return;
        }

        int binary_formats = 0;
        gl_.get_integerv(gl::num_program_binary_formats, &binary_formats);

        if (binary_formats <= 0) {
            core::log_info(i18n::key::logGlNoProgramBinary);

            return;
        }

        int length = 0;
        gl_.get_program_iv(program_, gl::program_binary_length, &length);

        if (length <= 0) {
            return;
        }

        std::vector<std::uint8_t> binary(static_cast<std::size_t>(length));
        unsigned int format = 0;
        int written = 0;

        gl_.get_program_binary(program_, length, &written, &format,
                               binary.data());

        if (written <= 0) {
            return;
        }

        if (!platform::file::write(
                platform::file::join(cache_directory_, "program.bin"),
                binary.data(), static_cast<std::size_t>(written))) {
            return;
        }

        char meta[128];

        std::snprintf(
            meta, sizeof(meta), "%s %016llx %u %d\n", shader_cache_format,
            static_cast<unsigned long long>(fingerprint()), format, written);

        platform::file::write_text(
            platform::file::join(cache_directory_, "program.meta"), meta);
    }

    void present(state &frame_state) override {
        static_cast<void>(frame_state);
        SDL_GL_SwapWindow(window_);
    }

  private:
    void release_capture() {
        if (capture_framebuffer_ != 0) {
            gl_.bind_framebuffer(gl::framebuffer, 0);
            gl_.delete_framebuffers(1, &capture_framebuffer_);
            capture_framebuffer_ = 0;
        }

        if (capture_texture_ != 0) {
            gl_.delete_textures(1, &capture_texture_);
            capture_texture_ = 0;
        }

        capture_width_ = 0;
        capture_height_ = 0;
        capture_active_ = false;
        capture_frame_active_ = false;
        capture_drawn_ = false;
    }

    void draw_indexed(std::size_t first_index, std::uint32_t count) {
        gl_.draw_elements(
            gl::triangles, static_cast<int>(count), gl::unsigned_int,
            reinterpret_cast<const void *>(static_cast<std::uintptr_t>(
                first_index * sizeof(std::uint32_t))));
    }

    std::uint64_t fingerprint() const {
        const char *version = gl_.get_string(gl::version);
        const char *renderer_info = gl_.get_string(gl::renderer_name);
        version = version != nullptr ? version : "";
        renderer_info = renderer_info != nullptr ? renderer_info : "";

        std::uint64_t hash = core::fnv1a_bytes(
            shader_cache_format, std::strlen(shader_cache_format));

        hash = core::fnv1a_bytes(shaders::ui_vert,
                                 std::strlen(shaders::ui_vert), hash);

        hash = core::fnv1a_bytes(shaders::ui_frag,
                                 std::strlen(shaders::ui_frag), hash);

        hash = core::fnv1a_bytes(version, std::strlen(version), hash);

        hash =
            core::fnv1a_bytes(renderer_info, std::strlen(renderer_info), hash);

        return hash;
    }

    bool compile_programs() {
        program_ = gl::program_create(gl_, shaders::ui_vert, shaders::ui_frag);

        if (program_ == 0) {
            core::log_error(i18n::key::logGlUiProgramFailed);

            return false;
        }

        std::uint32_t index =
            gl_.get_uniform_block_index(program_, "manotete_vertex_data");

        if (index != 0xFFFFFFFFu) {
            gl_.uniform_block_binding(program_, index, 0);
        }

        index = gl_.get_uniform_block_index(program_, "manotete_fragment_data");

        if (index != 0xFFFFFFFFu) {
            gl_.uniform_block_binding(program_, index, 1);
        }

        return true;
    }

    gl::functions gl_{};
    SDL_Window *window_ = nullptr;

    int pixel_height_ = 0;

    std::uint32_t capture_framebuffer_ = 0;
    std::uint32_t capture_texture_ = 0;
    int capture_width_ = 0;
    int capture_height_ = 0;
    bool capture_active_ = false;
    bool capture_frame_active_ = false;
    bool capture_drawn_ = false;

    float fragment_values_[8] = {0.0f, 0.0f, 0.0f, 0.0f,
                                 0.0f, 0.0f, 0.0f, 0.0f};

    bool text_mode_ = false;

    std::uint32_t vertex_array_ = 0;
    std::uint32_t vertex_buffer_ = 0;
    std::uint32_t index_buffer_ = 0;
    std::uint32_t vertex_uniforms_ = 0;
    std::uint32_t fragment_uniforms_ = 0;

    std::uint32_t program_ = 0;
    pipeline pipeline_ = pipeline::None;

    std::string cache_directory_;
};

std::unique_ptr<backend> create_backend() {
    return std::make_unique<gl_backend>();
}

} // namespace manotete::engine::gpu
