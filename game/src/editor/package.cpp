#include "manotete/game/data/package.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <string>
#include <string_view>

#include "manotete/engine/platform/file.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/package_flow.h"
#include "manotete/game/editor/package_worker.h"

namespace manotete::game::core {
namespace {
std::string sanitize_component(const std::string &value) {
    std::string result;
    result.reserve(value.size());

    std::ranges::transform(value, std::back_inserter(result), [](char ch) {
        const auto byte = static_cast<unsigned char>(ch);

        const bool unsafe = ch == '<' || ch == '>' || ch == ':' || ch == '"' ||
                            ch == '/' || ch == '\\' || ch == '|' || ch == '?' ||
                            ch == '*' || byte < 0x20;

        return unsafe ? '_' : ch;
    });

    while (!result.empty() && (result.back() == '.' || result.back() == ' ')) {
        result.pop_back();
    }

    return result;
}
} // namespace

/// Builds a safe package file name from an entity name and id.
/// @param name Display name of the entity.
/// @param id Folder id of the entity.
/// @param extension Package file extension.
/// @return A sanitized file name.
/// @throws std::bad_alloc when building the name allocates.
std::string package_export_filename(const std::string &name,
                                    const std::string &id,
                                    std::string_view extension) {
    std::string base = sanitize_component(name);

    if (base.empty()) {
        base = sanitize_component(id);
    }

    if (!engine::platform::file::has_extension(base, extension)) {
        base += extension;
    }

    return base;
}

void package_flow::close_modal() {
    detail::package_worker{this, &owner()}.close_modal();
}

void package_flow::confirm_overwrite() {
    detail::package_worker{this, &owner()}.confirm_overwrite();
}

void package_flow::start_import(const std::string &path, dialog_kind kind) {
    detail::package_worker{this, &owner()}.start_import(path, kind);
}

void package_flow::poll_import() {
    detail::package_worker{this, &owner()}.poll_import();
}

void package_flow::poll_export() {
    detail::package_worker{this, &owner()}.poll_export();
}

void package_flow::export_package(const std::string &path, dialog_kind kind) {
    detail::package_worker{this, &owner()}.export_package(path, kind);
}
} // namespace manotete::game::core
