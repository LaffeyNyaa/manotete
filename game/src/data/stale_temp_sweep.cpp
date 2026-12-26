#include "manotete/game/data/stale_temp_sweep.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace manotete::game::data {
namespace {
namespace fs = std::filesystem;

using engine::platform::file::file_io;

bool hex_token(std::string_view text) {
    return std::ranges::all_of(text, [](char symbol) {
        return (symbol >= '0' && symbol <= '9') ||
               (symbol >= 'a' && symbol <= 'f');
    });
}

bool name_matches(std::string_view name, const stale_entry_rule &rule) {
    if (name.empty() || name == "." || name == ".." ||
        name.find('/') != std::string_view::npos ||
        name.find('\\') != std::string_view::npos) {
        return false;
    }

    if (!name.starts_with(rule.prefix) || !name.ends_with(rule.suffix)) {
        return false;
    }

    const std::size_t head = rule.prefix.size();

    if (name.size() < head + rule.suffix.size()) {
        return false;
    }

    const std::string_view middle =
        name.substr(head, name.size() - head - rule.suffix.size());

    if (rule.head_token_length != 0U &&
        (middle.size() < rule.head_token_length ||
         !hex_token(middle.substr(0, rule.head_token_length)))) {
        return false;
    }

    if (rule.token_length == 0U) {
        return rule.marker.empty() ||
               middle.find(rule.marker) != std::string_view::npos;
    }

    if (middle.size() < rule.token_length) {
        return false;
    }

    const std::string_view token =
        middle.substr(middle.size() - rule.token_length);

    if (!hex_token(token)) {
        return false;
    }

    // A prefix-only rule names the whole entry: prefix + token and nothing
    // else, so a user's own file that merely starts the same way is untouched.
    if (rule.marker.empty()) {
        return middle.size() == rule.token_length;
    }

    return middle.find(rule.marker) != std::string_view::npos;
}

bool old_enough(const fs::path &target, const stale_entry_rule &rule) {
    if (rule.min_age_seconds <= 0) {
        return true;
    }

    std::error_code error;
    const fs::file_time_type written = fs::last_write_time(target, error);

    if (error) {
        return false;
    }

    const fs::file_time_type now = fs::file_time_type::clock::now();

    if (now <= written) {
        return false;
    }

    return std::chrono::duration_cast<std::chrono::seconds>(now - written)
               .count() >= rule.min_age_seconds;
}

/// @return True when Windows marks the entry as a reparse point. A junction
/// reports itself as a plain directory there, so `symlink_status` alone would
/// let the sweep walk or delete through one.
bool is_reparse_point(const fs::path &target) {
#ifdef _WIN32
    const DWORD attributes = GetFileAttributesW(target.c_str());

    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
    static_cast<void>(target);
    return false;
#endif
}

bool removable(const fs::path &target, const stale_entry_rule &rule) {
    std::error_code error;
    const fs::file_status status = fs::symlink_status(target, error);

    if (error || is_reparse_point(target)) {
        return false;
    }

    if (rule.directory) {
        return status.type() == fs::file_type::directory;
    }

    return status.type() == fs::file_type::regular;
}
} // namespace

std::size_t stale_temp_sweep::sweep(const std::string &directory,
                                    const stale_entry_rule &rule) {
    if (directory.empty()) {
        return 0U;
    }

    const fs::path root = file_io::native_path(directory);

    std::error_code error;

    fs::directory_iterator walker(
        root, fs::directory_options::skip_permission_denied, error);

    if (error) {
        return 0U;
    }

    std::size_t removed = 0U;

    for (const fs::directory_entry &entry : walker) {
        const std::string name = file_io::utf8_path(entry.path().filename());

        if (!name_matches(name, rule) || !removable(entry.path(), rule) ||
            !old_enough(entry.path(), rule)) {
            continue;
        }

        std::error_code removal;
        std::uintmax_t gone = 0U;

        if (rule.directory) {
            // The matched path is a whole tree the game itself staged, so it is
            // removed whole; its name already proved it is not library data.
            gone = fs::remove_all(entry.path(), removal);
        } else {
            gone = fs::remove(entry.path(), removal) ? 1U : 0U;
        }

        if (gone != 0U && !removal) {
            ++removed;
            continue;
        }

        engine::core::log_warning(engine::i18n::key::logFileRemoveFailed,
                                  name.c_str(), removal.message());
    }

    return removed;
}

std::size_t stale_temp_sweep::sweep_tree(const std::string &directory,
                                         const stale_entry_rule &rule,
                                         std::size_t max_depth) {
    std::size_t removed = sweep(directory, rule);

    if (directory.empty() || max_depth == 0U) {
        return removed;
    }

    const fs::path root = file_io::native_path(directory);

    std::error_code error;

    fs::directory_iterator walker(
        root, fs::directory_options::skip_permission_denied, error);

    if (error) {
        return removed;
    }

    for (const fs::directory_entry &entry : walker) {
        std::error_code status_error;

        const fs::file_status status =
            fs::symlink_status(entry.path(), status_error);

        // Only a real directory is entered: a link or junction would carry the
        // sweep outside the library it was told to clean.
        if (status_error || status.type() != fs::file_type::directory ||
            is_reparse_point(entry.path())) {
            continue;
        }

        removed +=
            sweep_tree(file_io::utf8_path(entry.path()), rule, max_depth - 1U);
    }

    return removed;
}
} // namespace manotete::game::data
