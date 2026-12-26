#include "manotete/game/recording/asset_copy_builder.h"

#include <filesystem>
#include <string>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/recording/asset_index.h"

namespace manotete::game::recording::recorder_detail {
namespace {
namespace keys = engine::i18n::key;
}

std::string asset_copy_builder::file_name_of(const std::string &path) {
    const std::size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

void asset_copy_builder::add_copy(std::vector<asset_copy> &copies,
                                  std::unordered_set<std::string> &stored,
                                  const std::string &source,
                                  const std::string &rel) {
    if (source.empty() || rel.empty()) {
        return;
    }

    if (!stored.insert(rel).second) {
        return;
    }

    copies.push_back(asset_copy{.source = source, .rel = rel});
}

std::string asset_copy_builder::add_map_asset(
    const asset_index &index, const std::string &map_id,
    const std::string &source, std::vector<asset_copy> &copies,
    std::unordered_set<std::string> &stored) {
    if (source.empty()) {
        return {};
    }

    std::string rel = stored_rel(index, source);

    if (rel.empty()) {
        const std::string name = file_name_of(source);

        if (name.empty() || map_id.empty()) {
            return {};
        }

        rel = "maps/" + map_id + "/" + name;
    }

    add_copy(copies, stored, source, rel);
    return rel;
}

void asset_copy_builder::make_directories(const std::string &directory) {
    if (directory.empty()) {
        return;
    }

    std::error_code code;

    std::filesystem::create_directories(
        engine::platform::file::file_io::native_path(directory), code);
}

void asset_copy_builder::warn_copy_failed(const std::string &rel) {
    const std::string detail = SDL_GetError();

    engine::core::log_warning(keys::logFileCopyFailed, rel.c_str(),
                              detail.c_str());
}

std::string asset_copy_builder::stored_rel(const asset_index &index,
                                           const std::string &path) {
    if (path.empty()) {
        return {};
    }

    const std::string *rel = index.find(path);

    return rel != nullptr ? *rel : std::string{};
}
} // namespace manotete::game::recording::recorder_detail
