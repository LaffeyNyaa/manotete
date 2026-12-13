#include "manotete/game/recording/journal.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "manotete/game/recording/recording_io.h"

namespace manotete::game::recording {
using recorder_detail::append_lines;
using recorder_detail::fail;
using recorder_detail::last_content_line;
using recorder_detail::read_lines;

bool append_events(const std::string &path,
                   const std::vector<std::string> &lines) {
    return append_lines(path, lines);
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
        if (lines.at(index).empty()) {
            continue;
        }

        event decoded;

        if (!decode_event(lines.at(index), decoded)) {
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
} // namespace manotete::game::recording
