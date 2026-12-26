#include "manotete/engine/core/log.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/log_state.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::core {
std::string_view log::level_name(log_level level) {
    switch (level) {
    case log_level::Info:
        return "INFO";
    case log_level::Warning:
        return "WARN";
    case log_level::Error:
        return "ERROR";
    }

    return "INFO";
}

std::vector<std::string> log::format_lines(log_level level,
                                           std::string_view text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
        text.remove_suffix(1);
    }

    const std::string head =
        detail::log_state::log_head(level, detail::log_state::now_calendar());

    std::vector<std::string> lines;

    for (std::size_t start = 0;;) {
        const std::size_t break_at = text.find('\n', start);

        const std::size_t stop =
            break_at == std::string_view::npos ? text.size() : break_at;

        std::string line(text.substr(start, stop - start));

        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        lines.push_back(head + line);

        if (break_at == std::string_view::npos) {
            break;
        }

        start = break_at + 1;
    }

    return lines;
}

void log::write(log_level level, std::string_view text) {
    detail::log_state::instance().write(level, text);
}

void log::message(log_level level, std::string_view key) {
    const std::string text(i18n::tr(key));
    write(level, text);
}

void log::close() { detail::log_state::instance().close(); }
} // namespace manotete::engine::core
