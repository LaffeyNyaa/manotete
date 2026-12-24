#ifndef MANOTETE_GAME_DATA_PACKAGE_SHARED_H
#define MANOTETE_GAME_DATA_PACKAGE_SHARED_H

#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/platform/archive.h"
#include "manotete/game/data/package.h"

namespace manotete::game::data {
/// Shared helpers for reading and staging entity packages.
class package_detail {
  public:
    static constexpr int version = 1;
    static constexpr std::string_view manifest_name = "manifest.json";
    static constexpr std::string_view asset_prefix = "assets/";

    /// A failed result whose localized text comes from `key`.
    static package_result fail(std::string_view key);

    /// A failure whose localized text takes `name` as its `{}`.
    static package_result fail_named(std::string_view key,
                                     const std::string &name);

    /// Creates the folders leading to `file_path`; content URIs never reach
    /// here.
    static bool ensure_parent(const std::string &file_path);

    /// A unique staging sibling under the preferences directory; content URIs
    /// cannot be written in place, so they are staged and copied over.
    static std::string temporary_path(std::string_view prefix);

    /// Whether `relative` stays inside the archive and names a file under
    /// `root`.
    static bool is_entity_asset(const std::string &relative,
                                const std::string &root);

    /// Reads the archive, validates its manifest and returns the normalized
    /// destination id; returns the localized failure, empty on success.
    static std::string
    load_package(const std::string &package_path,
                 std::vector<engine::platform::archive::entry> &entries,
                 nlohmann::ordered_json &manifest, package_info &info);
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_PACKAGE_SHARED_H
