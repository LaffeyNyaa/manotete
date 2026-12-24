#include "manotete/game/recording/journal.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "manotete/game/recording/recording_io.h"

namespace manotete::game::recording {
using recorder_detail::recorder_io;

bool journal_io::append_events(const std::string &path,
                               const std::vector<std::string> &lines) {
    return recorder_io::append_lines(path, lines);
}

bool journal_io::read_events(const std::string &path, std::vector<event> &out,
                             std::string &error) {
    error.clear();
    out.clear();

    std::vector<std::string> lines;

    if (!recorder_io::read_lines(path, lines)) {
        return recorder_io::fail(error, engine::i18n::key::packageErrorOpen);
    }

    const std::size_t final_line = recorder_io::last_content_line(lines);
    std::vector<event> result;

    for (std::size_t index = 0; index < lines.size(); ++index) {
        if (lines.at(index).empty()) {
            continue;
        }

        event decoded;

        if (!event::decode(lines.at(index), decoded)) {
            if (index == final_line) {
                break;
            }

            return recorder_io::fail(error,
                                     engine::i18n::key::packageErrorFormat);
        }

        result.push_back(std::move(decoded));
    }

    out = std::move(result);
    return true;
}
} // namespace manotete::game::recording
