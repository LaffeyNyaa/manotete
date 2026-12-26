#include "manotete/engine/online/sse.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace manotete::engine::online {
namespace {
void process_field(sse_decoder &decoder, std::string_view line) {
    std::string_view value;

    const std::size_t colon = line.find(':');

    if (colon != std::string_view::npos) {
        value = line.substr(colon + 1);
        line = line.substr(0, colon);
    }

    if (!value.empty() && value.front() == ' ') {
        value.remove_prefix(1);
    }

    if (line == "event") {
        decoder.event.assign(value);
        decoder.has_event = true;
    } else if (line == "data") {
        const std::size_t joined =
            decoder.data.size() + (decoder.has_data ? 1 : 0);

        if (joined + value.size() > sse_data_limit_bytes) {
            decoder.overflowed = true;
            decoder.data.clear();
            decoder.has_data = false;
            return;
        }

        if (decoder.has_data) {
            decoder.data.push_back('\n');
        }

        decoder.data.append(value);
        decoder.has_data = true;
    }
}

void finish_line(sse_decoder &decoder, std::vector<sse_event> &out_events) {
    if (!decoder.line.empty()) {
        process_field(decoder, decoder.line);
        decoder.line.clear();
        return;
    }

    if (!decoder.has_data && !decoder.has_event) {
        return;
    }

    sse_event event;
    event.event = std::move(decoder.event);
    event.data = std::move(decoder.data);
    out_events.push_back(std::move(event));
    decoder.event.clear();
    decoder.data.clear();
    decoder.has_event = false;
    decoder.has_data = false;
}
} // namespace

void sse_decoder::feed(std::string_view bytes,
                       std::vector<sse_event> &out_events) {
    auto &decoder = *this;

    if (decoder.overflowed) {
        return;
    }

    for (const char byte : bytes) {
        if (decoder.after_carriage_return) {
            decoder.after_carriage_return = false;

            if (byte == '\n') {
                continue;
            }
        }

        if (byte == '\r') {
            finish_line(decoder, out_events);
            decoder.after_carriage_return = true;
        } else if (byte == '\n') {
            finish_line(decoder, out_events);
        } else {
            if (decoder.line.size() >= sse_line_limit_bytes) {
                decoder.overflowed = true;
                decoder.line.clear();
                return;
            }

            decoder.line.push_back(byte);
        }

        if (decoder.overflowed) {
            return;
        }
    }
}
} // namespace manotete::engine::online
