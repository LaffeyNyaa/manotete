#include "manotete/engine/gpu/gl_function_loader.h"

#include <bit>
#include <cstdint>
#include <memory>
#include <type_traits>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::gpu::gl {
struct gl_function_loader::impl {
    explicit impl(functions &target) : api(target) {}
    bool load();
    functions &api;
};

bool gl_function_loader::impl::load() {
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

gl_function_loader::gl_function_loader(functions &api)
    : impl_(std::make_unique<impl>(api)) {}

gl_function_loader::~gl_function_loader() = default;

bool gl_function_loader::load() { return impl_->load(); }
} // namespace manotete::engine::gpu::gl
