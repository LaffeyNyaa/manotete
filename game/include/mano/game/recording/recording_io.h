#pragma once

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

namespace mano::game::recording::recorder_detail {

/** The localized text of one i18n key; errors and logs keep it as a string
    because `tr` returns a view into the text tables. */
inline std::string localized(std::string_view key) {
    return std::string(engine::i18n::tr(key));
}

/** Fills `error` with the localized text of `key`, so a caller can write
    `return fail(error, key);`. */
inline bool fail(std::string &error, std::string_view key) {
    error = localized(key);
    return false;
}

/** Reads a journal or definition log as lines; false when it cannot be opened.
 */
inline bool read_lines(const std::string &path, std::vector<std::string> &out) {
    namespace file = engine::platform::file;

    std::ifstream stream(file::native_path(path), std::ios::binary);

    if (!stream.is_open()) {
        return false;
    }

    std::string line;

    while (std::getline(stream, line)) {
        out.push_back(std::move(line));
    }

    return !stream.bad();
}

/** Index of the last non-empty line, or size() when the file is blank; a torn
    final line left by a crash is skipped instead of rejecting the whole file.
 */
inline std::size_t last_content_line(const std::vector<std::string> &lines) {
    for (std::size_t index = lines.size(); index > 0; --index) {
        if (!lines[index - 1].empty()) {
            return index - 1;
        }
    }

    return lines.size();
}

/** Appends encoded log lines as-is; on a failed write the file is rolled back
   to its previous length, because a torn line left in the middle would make
   every later append unreadable. */
inline bool append_lines(const std::string &path,
                         const std::vector<std::string> &lines) {
    namespace file = engine::platform::file;

    const std::optional<std::size_t> before = file::size(path);

    std::ofstream stream(file::native_path(path),
                         std::ios::binary | std::ios::app);

    if (!stream.is_open()) {
        return false;
    }

    bool ok = true;

    for (const std::string &line : lines) {
        stream.write(line.data(), static_cast<std::streamsize>(line.size()));

        if (!stream) {
            ok = false;
            break;
        }
    }

    if (ok) {
        stream.flush();
        ok = static_cast<bool>(stream);
    }

    stream.close();

    if (!ok) {
        if (before.has_value()) {
            std::error_code code;

            std::filesystem::resize_file(file::native_path(path), *before,
                                         code);
        } else {
            file::remove(path);
        }
    }

    return ok;
}

/** Appends one encoded log line; `line` must be terminated by the caller. */
inline bool append_line(const std::string &path, const std::string &line) {
    std::vector<std::string> lines;
    lines.push_back(line);
    return append_lines(path, lines);
}

} // namespace mano::game::recording::recorder_detail
