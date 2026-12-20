#include "manotete/engine/gpu/gl_api.h"

#include <array>
#include <bit>
#include <cstdint>
#include <string_view>
#include <type_traits>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::gpu::gl {
namespace {
/// One shader stage to compile: its GL stage type, its source and the label
/// failures carry; bundled so a swapped pair of stages cannot compile.
struct shader_stage {
    std::uint32_t type;
    std::string_view source;
    std::string_view label;
};

std::uint32_t shader_create(const functions &api, const shader_stage &stage) {
    const std::uint32_t shader = api.create_shader(stage.type);

    if (shader == 0) {
        core::log_error(i18n::key::logGlShaderCreateFailed, stage.label,
                        stage.type, api.get_error());

        return 0;
    }

    const char *const text = stage.source.data();
    const int length = static_cast<int>(stage.source.size());

    api.shader_source(shader, 1, &text, &length);
    api.compile_shader(shader);

    int status = 0;
    api.get_shader_iv(shader, gl::compile_status, &status);

    if (status == 0) {
        std::array<char, 1024> log{};
        int info_length = 0;

        api.get_shader_info_log(shader, static_cast<int>(log.size()),
                                &info_length, log.data());

        core::log_error(i18n::key::logGlShaderCompileFailed, stage.label,
                        log.data());

        api.delete_shader(shader);
        return 0;
    }

    return shader;
}
} // namespace

bool load(functions &api) {
    bool loaded = true;

    const auto resolve = [&](auto &target, const char *name) {
        SDL_FunctionPointer address = SDL_GL_GetProcAddress(name);

        if (address == nullptr) {
            core::log_error(i18n::key::logGlFunctionMissing, name);
            loaded = false;
            return;
        }

        using entry_point = std::remove_reference_t<decltype(target)>;

        target = std::bit_cast<entry_point>(address);
    };

    resolve(api.clear, "glClear");
    resolve(api.clear_color, "glClearColor");
    resolve(api.viewport, "glViewport");
    resolve(api.enable, "glEnable");
    resolve(api.blend_func, "glBlendFunc");
    resolve(api.gen_buffers, "glGenBuffers");
    resolve(api.delete_buffers, "glDeleteBuffers");
    resolve(api.bind_buffer, "glBindBuffer");
    resolve(api.bind_buffer_base, "glBindBufferBase");
    resolve(api.buffer_data, "glBufferData");
    resolve(api.gen_vertex_arrays, "glGenVertexArrays");
    resolve(api.bind_vertex_array, "glBindVertexArray");
    resolve(api.delete_vertex_arrays, "glDeleteVertexArrays");
    resolve(api.gen_textures, "glGenTextures");
    resolve(api.delete_textures, "glDeleteTextures");
    resolve(api.bind_texture, "glBindTexture");
    resolve(api.tex_parameter_i, "glTexParameteri");
    resolve(api.tex_image_2d, "glTexImage2D");
    resolve(api.tex_sub_image_2d, "glTexSubImage2D");
    resolve(api.active_texture, "glActiveTexture");
    resolve(api.pixel_store_i, "glPixelStorei");
    resolve(api.gen_framebuffers, "glGenFramebuffers");
    resolve(api.delete_framebuffers, "glDeleteFramebuffers");
    resolve(api.bind_framebuffer, "glBindFramebuffer");
    resolve(api.framebuffer_texture_2d, "glFramebufferTexture2D");
    resolve(api.check_framebuffer_status, "glCheckFramebufferStatus");
    resolve(api.read_pixels, "glReadPixels");
    resolve(api.create_shader, "glCreateShader");
    resolve(api.shader_source, "glShaderSource");
    resolve(api.compile_shader, "glCompileShader");
    resolve(api.get_shader_iv, "glGetShaderiv");
    resolve(api.get_shader_info_log, "glGetShaderInfoLog");
    resolve(api.delete_shader, "glDeleteShader");
    resolve(api.create_program, "glCreateProgram");
    resolve(api.attach_shader, "glAttachShader");
    resolve(api.link_program, "glLinkProgram");
    resolve(api.get_program_iv, "glGetProgramiv");
    resolve(api.get_program_info_log, "glGetProgramInfoLog");
    resolve(api.delete_program, "glDeleteProgram");
    resolve(api.use_program, "glUseProgram");
    resolve(api.get_uniform_block_index, "glGetUniformBlockIndex");
    resolve(api.uniform_block_binding, "glUniformBlockBinding");
    resolve(api.get_program_binary, "glGetProgramBinary");
    resolve(api.program_binary, "glProgramBinary");
    resolve(api.vertex_attrib_pointer, "glVertexAttribPointer");
    resolve(api.enable_vertex_attrib_array, "glEnableVertexAttribArray");
    resolve(api.draw_elements, "glDrawElements");
    resolve(api.get_error, "glGetError");
    resolve(api.get_integerv, "glGetIntegerv");
    resolve(api.get_string, "glGetString");

    return loaded;
}

std::uint32_t program_create(const functions &api,
                             const shader_sources &sources) {
    const std::uint32_t vertex =
        shader_create(api, {
                               .type = gl::vertex_shader,
                               .source = sources.vertex,
                               .label = "vertex",
                           });

    if (vertex == 0) {
        return 0;
    }

    const std::uint32_t fragment =
        shader_create(api, {
                               .type = gl::fragment_shader,
                               .source = sources.fragment,
                               .label = "fragment",
                           });

    if (fragment == 0) {
        api.delete_shader(vertex);
        return 0;
    }

    const std::uint32_t program = api.create_program();

    if (program == 0) {
        core::log_error(i18n::key::logGlProgramCreateFailed);
        api.delete_shader(vertex);
        api.delete_shader(fragment);
        return 0;
    }

    api.attach_shader(program, vertex);
    api.attach_shader(program, fragment);
    api.link_program(program);

    int status = 0;
    api.get_program_iv(program, gl::link_status, &status);
    api.delete_shader(vertex);
    api.delete_shader(fragment);

    if (status == 0) {
        std::array<char, 1024> log{};
        int info_length = 0;

        api.get_program_info_log(program, static_cast<int>(log.size()),
                                 &info_length, log.data());

        core::log_error(i18n::key::logGlProgramLinkFailed, log.data());

        api.delete_program(program);
        return 0;
    }

    return program;
}
} // namespace manotete::engine::gpu::gl
