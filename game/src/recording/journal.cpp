#include "mano/game/recording/journal.h"

#include <cstddef>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

namespace mano::game::recording {

namespace {

bool fail(std::string &error, std::string_view key) {
    error = std::string(engine::i18n::tr(key));
    return false;
}

bool read_lines(const std::string &path, std::vector<std::string> &out) {
    std::ifstream stream(engine::platform::file::native_path(path),
                         std::ios::binary);

    if (!stream.is_open()) {
        return false;
    }

    std::string line;

    while (std::getline(stream, line)) {
        out.push_back(std::move(line));
    }

    return !stream.bad();
}

std::size_t last_content_line(const std::vector<std::string> &lines) {
    for (std::size_t index = lines.size(); index > 0; --index) {
        if (!lines[index - 1].empty()) {
            return index - 1;
        }
    }

    return lines.size();
}

} // namespace

bool append_events(const std::string &path,
                   const std::vector<std::string> &lines) {
    std::ofstream stream(engine::platform::file::native_path(path),
                         std::ios::binary | std::ios::app);

    if (!stream.is_open()) {
        return false;
    }

    for (const std::string &line : lines) {
        stream.write(line.data(), static_cast<std::streamsize>(line.size()));

        if (!stream) {
            return false;
        }
    }

    stream.flush();
    return static_cast<bool>(stream);
}

bool read_events(const std::string &path, std::vector<event> &out,
                 std::string &error) {
    error.clear();
    out.clear();

    std::vector<std::string> lines;

    if (!read_lines(path, lines)) {
        return fail(error, engine::i18n::key::packageErrorOpen);
    }

    const std::size_t final_line = last_content_line(lines);
    std::vector<event> result;

    for (std::size_t index = 0; index < lines.size(); ++index) {
        if (lines[index].empty()) {
            continue;
        }

        event decoded;

        if (!decode_event(lines[index], decoded)) {
            if (index == final_line) {
                break;
            }

            return fail(error, engine::i18n::key::packageErrorFormat);
        }

        result.push_back(std::move(decoded));
    }

    out = std::move(result);
    return true;
}

} // namespace mano::game::recording
