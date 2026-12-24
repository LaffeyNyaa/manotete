#include "manotete/engine/gpu/shader_cache.h"

#include <cstdlib>
#include <string>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"

namespace manotete::engine::gpu {
std::string shader_cache::shader_cache_directory() {
    const std::string user = platform::paths::pref_directory();

    if (user.empty()) {
        return {};
    }

    const std::string directory =
        platform::file::join({.directory = user, .name = "cache/shaders"});

    platform::file::file_io::make_dir(directory);
    return directory;
}

void shader_cache::clear_shader_cache_directory() {
    const std::string directory = shader_cache_directory();

    if (directory.empty()) {
        return;
    }

    platform::file::file_io::remove_tree(directory);
    platform::file::file_io::make_dir(directory);

    core::log_info(i18n::key::logShaderCacheCleared);
}
} // namespace manotete::engine::gpu
