#include "manotete/engine/gpu/gl_program_cache.h"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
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
constexpr std::string_view shader_cache_format = "manoteteglsl2";

class program_cache_parser {
  public:
    static bool read_meta(std::string_view meta, std::uint64_t identity,
                          unsigned int &format, int &length) {
        const std::string_view marker = shader_cache_format;

        if (!meta.starts_with(marker)) {
            return false;
        }

        std::string_view rest = meta.substr(marker.size());
        std::uint64_t stored = 0;

        if (!read_number(rest, stored, 16) || !read_number(rest, format, 10) ||
            !read_number(rest, length, 10)) {
            return false;
        }

        return stored == identity && length > 0;
    }

  private:
    template <typename number_type>
    static bool read_number(std::string_view &source, number_type &value,
                            int base) {
        const std::size_t start = source.find_first_not_of(" \t\n\r");

        if (start == std::string_view::npos) {
            return false;
        }

        const auto result =
            std::from_chars(source.begin() + static_cast<std::ptrdiff_t>(start),
                            source.end(), value, base);

        if (result.ec != std::errc{}) {
            return false;
        }

        source.remove_prefix(
            static_cast<std::size_t>(result.ptr - source.data()));

        return true;
    }
};
} // namespace

struct gl_program_cache::impl {
    std::string directory;

    static std::uint64_t fingerprint(gl::functions &api);

    bool read_meta(std::uint64_t identity, unsigned int &format, int &length);

    std::optional<std::vector<std::uint8_t>> read_binary(int length);

    std::uint32_t load(gl::functions &api);

    void store(gl::functions &api, std::uint32_t program);
};

std::uint64_t gl_program_cache::impl::fingerprint(gl::functions &api) {
    const char *const raw_version = api.get_string(gl::version);

    const std::string_view version = raw_version != nullptr
                                         ? std::string_view{raw_version}
                                         : std::string_view{};

    const char *const raw_renderer = api.get_string(gl::renderer_name);

    const std::string_view renderer_info = raw_renderer != nullptr
                                               ? std::string_view{raw_renderer}
                                               : std::string_view{};

    const std::string_view vertex_source = shaders::ui_vert;
    const std::string_view fragment_source = shaders::ui_frag;

    std::uint64_t hash = core::fnv1a_bytes(shader_cache_format.data(),
                                           shader_cache_format.size());

    hash =
        core::fnv1a_bytes(vertex_source.data(), vertex_source.size(), {hash});

    hash = core::fnv1a_bytes(fragment_source.data(), fragment_source.size(),
                             {hash});

    hash = core::fnv1a_bytes(version.data(), version.size(), {hash});

    hash =
        core::fnv1a_bytes(renderer_info.data(), renderer_info.size(), {hash});

    return hash;
}

bool gl_program_cache::impl::read_meta(std::uint64_t identity,
                                       unsigned int &format, int &length) {
    const std::string path =
        platform::file::join({.directory = directory, .name = "program.meta"});

    std::string meta;

    try {
        meta = platform::file::file_io::read_text(path);
    } catch (const std::runtime_error &) {
        return false;
    }

    return program_cache_parser::read_meta(meta, identity, format, length);
}

std::optional<std::vector<std::uint8_t>>
gl_program_cache::impl::read_binary(int length) {
    try {
        std::vector<std::uint8_t> binary =
            platform::file::file_io::read(platform::file::join(
                {.directory = directory, .name = "program.bin"}));

        if (binary.size() != static_cast<std::size_t>(length)) {
            return std::nullopt;
        }

        return binary;
    } catch (const std::runtime_error &) {
        return std::nullopt;
    }
}

std::uint32_t gl_program_cache::impl::load(gl::functions &api) {
    if (directory.empty()) {
        return 0;
    }

    unsigned int format = 0;
    int length = 0;

    if (!read_meta(impl::fingerprint(api), format, length)) {
        return 0;
    }

    const std::optional<std::vector<std::uint8_t>> binary = read_binary(length);

    if (!binary.has_value()) {
        return 0;
    }

    const std::uint32_t program = api.create_program();

    if (program == 0) {
        return 0;
    }

    api.program_binary(program, format, binary->data(), length);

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

    if (!platform::file::file_io::write(
            platform::file::join(
                {.directory = directory, .name = "program.bin"}),
            binary.data(), static_cast<std::size_t>(written))) {
        return;
    }

    const std::string meta =
        std::format("{} {:016x} {} {}\n", shader_cache_format,
                    impl::fingerprint(api), format, written);

    platform::file::file_io::write_text(
        platform::file::join({.directory = directory, .name = "program.meta"}),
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
