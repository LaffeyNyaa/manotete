#include "manotete/inference/log.h"

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

namespace manotete::inference {
namespace {
struct log_sink {
    void install(log_callback callback, void *userdata) {
        installed_callback = callback;
        installed_userdata = userdata;
    }

    void dispatch(manotete_log_level level, manotete_log_stage stage,
                  std::int64_t first, std::int64_t second, std::int64_t third,
                  std::string_view text) const {
        if (installed_callback == nullptr) {
            return;
        }

        const std::string message(text);

        installed_callback(installed_userdata, level, stage, first, second,
                           third, message.empty() ? nullptr : message.c_str());
    }

    log_callback installed_callback = nullptr;
    void *installed_userdata = nullptr;
};

log_sink &sink() {
    static log_sink instance;
    return instance;
}
} // namespace

void set_log_callback(log_callback callback, void *userdata) {
    sink().install(callback, userdata);
}

void log_record(manotete_log_level level, manotete_log_stage stage) {
    sink().dispatch(level, stage, 0, 0, 0, {});
}

void log_record(manotete_log_level level, manotete_log_stage stage,
                std::string_view text) {
    sink().dispatch(level, stage, 0, 0, 0, text);
}

void log_record(manotete_log_level level, manotete_log_stage stage,
                std::int64_t first, std::int64_t second, std::int64_t third) {
    sink().dispatch(level, stage, first, second, third, {});
}

std::uint64_t now_ms() {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

void log_elapsed(manotete_log_level level, manotete_log_stage stage,
                 std::uint64_t start_ms) {
    log_record(level, stage, static_cast<std::int64_t>(now_ms() - start_ms));
}
} // namespace manotete::inference
