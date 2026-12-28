#include "manotete/engine/gpu/gl_api.h"

#include <array>
#include <cstdint>
#include <string_view>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::gpu::gl {
namespace {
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
