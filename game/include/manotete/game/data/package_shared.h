#pragma once

#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/platform/archive.h"
#include "manotete/game/data/package.h"

namespace manotete::game::data::package_detail {

inline constexpr int version = 1;
inline constexpr std::string_view manifest_name = "manifest.json";
inline constexpr std::string_view asset_prefix = "assets/";

/** A failed result whose localized text comes from `key`. */
package_result fail(std::string_view key);

/** A failure whose localized text takes `name` as its `%s`. */
package_result fail_named(std::string_view key, const std::string &name);

/** Creates the folders leading to `file_path`; content URIs never reach
    here. */
bool ensure_parent(const std::string &file_path);

/** A unique staging sibling under the preferences directory; content URIs
    cannot be written in place, so they are staged and copied over. */
std::string temporary_path(std::string_view prefix);

/** Whether `relative` stays inside the archive and names a file under
    `root`. */
inline bool is_entity_asset(const std::string &relative,
                            const std::string &root) {
    return engine::platform::archive::safe_relative(relative) &&
           relative.size() > root.size() && relative.rfind(root, 0) == 0;
}

/** Reads the archive, validates its manifest and returns the normalized
    destination id; returns the localized failure, empty on success. */
std::string load_package(const std::string &package_path,
                         std::vector<engine::platform::archive::entry> &entries,
                         nlohmann::ordered_json &manifest, package_info &info);

} // namespace manotete::game::data::package_detail
