#include "manotete/engine/online/sse.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace manotete::engine::online {
void sse_decoder::process_field(std::string_view field) {
    std::string_view value;

    const std::size_t colon = field.find(':');

    if (colon != std::string_view::npos) {
        value = field.substr(colon + 1);
        field = field.substr(0, colon);
    }

    if (!value.empty() && value.front() == ' ') {
        value.remove_prefix(1);
    }

    if (field == "event") {
        event.assign(value);
        has_event = true;
    } else if (field == "data") {
        const std::size_t joined = data.size() + (has_data ? 1 : 0);

        if (joined + value.size() > sse_data_limit_bytes) {
            overflowed = true;
            data.clear();
            has_data = false;
            return;
        }

        if (has_data) {
            data.push_back('\n');
        }

        data.append(value);
        has_data = true;
    }
}

void sse_decoder::finish_line(std::vector<sse_event> &out_events) {
    if (!line.empty()) {
        process_field(line);
        line.clear();
        return;
    }

    if (!has_data && !has_event) {
        return;
    }

    sse_event event_item;
    event_item.event = std::move(event);
    event_item.data = std::move(data);
    out_events.push_back(std::move(event_item));
    event.clear();
    data.clear();
    has_event = false;
    has_data = false;
}

void sse_decoder::feed(std::string_view bytes,
                       std::vector<sse_event> &out_events) {
    if (overflowed) {
        return;
    }

    for (const char byte : bytes) {
        if (after_carriage_return) {
            after_carriage_return = false;

            if (byte == '\n') {
                continue;
            }
        }

        if (byte == '\r') {
            finish_line(out_events);
            after_carriage_return = true;
        } else if (byte == '\n') {
            finish_line(out_events);
        } else {
            if (line.size() >= sse_line_limit_bytes) {
                overflowed = true;
                line.clear();
                return;
            }

            line.push_back(byte);
        }

        if (overflowed) {
            return;
        }
    }
}
} // namespace manotete::engine::online
