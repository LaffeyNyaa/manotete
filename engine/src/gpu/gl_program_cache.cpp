#include "manotete/engine/gpu/gl_program_cache.h"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/gl_api.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"

#include "shaders_embedded.h"

namespace manotete::engine::gpu {
namespace {
/** Marks the cached programs as belonging to this backend; a view because the
    fingerprint hashes it and the metadata compares against it, both without
    copying. */
constexpr std::string_view shader_cache_format = "manoteteglsl2";

/** Reads one whitespace-separated integer from the front of `source`, advancing
    it past the consumed digits; the cache metadata is machine-written, so a
    malformed line is simply treated as a miss. */
template <typename Number>
bool read_number(std::string_view &source, Number &value, int base) {
    const std::size_t start = source.find_first_not_of(" \t\n\r");

    if (start == std::string_view::npos) {
        return false;
    }

    const char *const first = source.data() + start;
    const char *const last = source.data() + source.size();
    const auto result = std::from_chars(first, last, value, base);

    if (result.ec != std::errc{}) {
        return false;
    }

    source = std::string_view(result.ptr,
                              static_cast<std::size_t>(last - result.ptr));

    return true;
}
} // namespace

struct gl_program_cache::impl {
    std::string directory;

    std::uint64_t fingerprint(gl::functions &api) const;

    bool read_meta(std::uint64_t identity, unsigned int &format, int &length);

    bool read_binary(int length, std::vector<std::uint8_t> &binary);

    std::uint32_t load(gl::functions &api);

    void store(gl::functions &api, std::uint32_t program);
};

std::uint64_t gl_program_cache::impl::fingerprint(gl::functions &api) const {
    const char *version = api.get_string(gl::version);
    const char *renderer_info = api.get_string(gl::renderer_name);

    version = version != nullptr ? version : "";
    renderer_info = renderer_info != nullptr ? renderer_info : "";

    std::uint64_t hash = core::fnv1a_bytes(shader_cache_format.data(),
                                           shader_cache_format.size());

    hash = core::fnv1a_bytes(shaders::ui_vert, std::strlen(shaders::ui_vert),
                             {hash});

    hash = core::fnv1a_bytes(shaders::ui_frag, std::strlen(shaders::ui_frag),
                             {hash});

    hash = core::fnv1a_bytes(version, std::strlen(version), {hash});

    hash = core::fnv1a_bytes(renderer_info, std::strlen(renderer_info), {hash});

    return hash;
}

bool gl_program_cache::impl::read_meta(std::uint64_t identity,
                                       unsigned int &format, int &length) {
    const std::string path = platform::file::join(directory, "program.meta");

    std::string meta;

    try {
        meta = platform::file::read_text(path);
    } catch (const std::runtime_error &) {
        return false;
    }

    std::uint64_t stored = 0;

    std::string_view rest{meta};
    const std::string_view marker = shader_cache_format;

    if (!rest.starts_with(marker)) {
        return false;
    }

    rest = rest.substr(marker.size());

    if (!read_number(rest, stored, 16) || !read_number(rest, format, 10) ||
        !read_number(rest, length, 10)) {
        return false;
    }

    return stored == identity && length > 0;
}

bool gl_program_cache::impl::read_binary(int length,
                                         std::vector<std::uint8_t> &binary) {
    try {
        binary = platform::file::read(
            platform::file::join(directory, "program.bin"));
    } catch (const std::runtime_error &) {
        return false;
    }

    return binary.size() == static_cast<std::size_t>(length);
}

std::uint32_t gl_program_cache::impl::load(gl::functions &api) {
    if (directory.empty()) {
        return 0;
    }

    unsigned int format = 0;
    int length = 0;

    if (!read_meta(fingerprint(api), format, length)) {
        return 0;
    }

    std::vector<std::uint8_t> binary;

    if (!read_binary(length, binary)) {
        return 0;
    }

    const std::uint32_t program = api.create_program();

    if (program == 0) {
        return 0;
    }

    api.program_binary(program, format, binary.data(), length);

    int status = 0;
    api.get_program_iv(program, gl::link_status, &status);

    if (status != 0) {
        return program;
    }

    api.delete_program(program);
    return 0;
}

void gl_program_cache::impl::store(gl::functions &api, std::uint32_t program) {
    if (directory.empty() || program == 0) {
        return;
    }

    int binary_formats = 0;
    api.get_integerv(gl::num_program_binary_formats, &binary_formats);

    if (binary_formats <= 0) {
        core::log_info(i18n::key::logGlNoProgramBinary);
        return;
    }

    int length = 0;
    api.get_program_iv(program, gl::program_binary_length, &length);

    if (length <= 0) {
        return;
    }

    std::vector<std::uint8_t> binary(static_cast<std::size_t>(length));
    unsigned int format = 0;
    int written = 0;

    api.get_program_binary(program, length, &written, &format, binary.data());

    if (written <= 0) {
        return;
    }

    if (!platform::file::write(platform::file::join(directory, "program.bin"),
                               binary.data(),
                               static_cast<std::size_t>(written))) {
        return;
    }

    const std::string meta =
        std::format("{} {:016x} {} {}\n", shader_cache_format, fingerprint(api),
                    format, written);

    platform::file::write_text(platform::file::join(directory, "program.meta"),
                               meta);
}

gl_program_cache::gl_program_cache(std::string directory)
    : impl_(std::make_unique<impl>(impl{std::move(directory)})) {}

gl_program_cache::~gl_program_cache() = default;

std::uint32_t gl_program_cache::load(gl::functions &api) {
    return impl_->load(api);
}

void gl_program_cache::store(gl::functions &api, std::uint32_t program) {
    impl_->store(api, program);
}
} // namespace manotete::engine::gpu
