#include "manotete/inference/log_sink.h"

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

namespace manotete::inference {
log_sink &log_sink::instance() {
    static log_sink sink;
    return sink;
}

void log_sink::install(log_callback callback, void *userdata) {
    instance().installed_callback_ = callback;
    instance().installed_userdata_ = userdata;
}

void log_sink::record(manotete_log_level level, manotete_log_stage stage) {
    instance().dispatch(level, stage, 0, 0, 0, {});
}

void log_sink::record(manotete_log_level level, manotete_log_stage stage,
                      std::string_view text) {
    instance().dispatch(level, stage, 0, 0, 0, text);
}

void log_sink::record(manotete_log_level level, manotete_log_stage stage,
                      std::int64_t first, std::int64_t second,
                      std::int64_t third) {
    instance().dispatch(level, stage, first, second, third, {});
}

void log_sink::elapsed(manotete_log_level level, manotete_log_stage stage,
                       std::uint64_t start_ms) {
    record(level, stage,
           static_cast<std::int64_t>(log_sink::now_ms() - start_ms));
}

std::uint64_t log_sink::now_ms() {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

void log_sink::dispatch(manotete_log_level level, manotete_log_stage stage,
                        std::int64_t first, std::int64_t second,
                        std::int64_t third, std::string_view text) const {
    if (installed_callback_ == nullptr) {
        return;
    }

    const std::string message(text);

    installed_callback_(installed_userdata_, level, stage, first, second, third,
                        message.empty() ? nullptr : message.c_str());
}
} // namespace manotete::inference
