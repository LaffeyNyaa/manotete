#include "manotete/game/recording/recording_io.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "manotete/engine/platform/file.h"

namespace manotete::game::recording::recorder_detail {
bool recorder_io::fail(std::string &error, std::string_view key) {
    error = localized(key);
    return false;
}

bool recorder_io::read_lines(const std::string &path,
                             std::vector<std::string> &out) {
    namespace file = engine::platform::file;

    std::ifstream stream(file::file_io::native_path(path), std::ios::binary);

    if (!stream.is_open()) {
        return false;
    }

    std::string line;

    while (std::getline(stream, line)) {
        out.push_back(std::move(line));
    }

    return !stream.bad();
}

std::size_t
recorder_io::last_content_line(const std::vector<std::string> &lines) {
    for (std::size_t index = lines.size(); index > 0; --index) {
        if (!lines.at(index - 1).empty()) {
            return index - 1;
        }
    }

    return lines.size();
}

bool recorder_io::append_lines(const std::string &path,
                               const std::vector<std::string> &lines) {
    namespace file = engine::platform::file;

    const std::optional<std::size_t> before = file::file_io::size(path);

    std::ofstream stream(file::file_io::native_path(path),
                         static_cast<std::ios_base::openmode>(
                             static_cast<std::uint64_t>(std::ios::binary) |
                             static_cast<std::uint64_t>(std::ios::app)));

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

            std::filesystem::resize_file(file::file_io::native_path(path),
                                         *before, code);
        } else {
            file::file_io::remove(path);
        }
    }

    return ok;
}

bool recorder_io::append_line(const std::string &path, std::string_view line) {
    const std::vector<std::string> lines{std::string(line)};
    return recorder_io::append_lines(path, lines);
}
} // namespace manotete::game::recording::recorder_detail
