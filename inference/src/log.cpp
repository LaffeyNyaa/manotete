/* Diagnostics sink handed to the game by mano_inference_set_log. */

#include "mano/inference/log.h"

#include <chrono>
#include <string>

namespace mano::inference {

namespace {

class log_sink {
  public:
    void install(log_callback callback, void *userdata) {
        callback_ = callback;
        userdata_ = userdata;
    }

    void dispatch(mano_log_level level, mano_log_stage stage,
                  std::int64_t first, std::int64_t second, std::int64_t third,
                  std::string_view text) {
        if (callback_ == nullptr) {
            return;
        }

        const std::string message(text);

        callback_(userdata_, level, stage, first, second, third,
                  message.empty() ? nullptr : message.c_str());
    }

  private:
    log_callback callback_ = nullptr;
    void *userdata_ = nullptr;
};

log_sink &sink() {
    static log_sink instance;
    return instance;
}

} // namespace

void set_log_callback(log_callback callback, void *userdata) {
    sink().install(callback, userdata);
}

void log_record(mano_log_level level, mano_log_stage stage) {
    sink().dispatch(level, stage, 0, 0, 0, {});
}

void log_record(mano_log_level level, mano_log_stage stage,
                std::string_view text) {
    sink().dispatch(level, stage, 0, 0, 0, text);
}

void log_record(mano_log_level level, mano_log_stage stage, std::int64_t first,
                std::int64_t second, std::int64_t third) {
    sink().dispatch(level, stage, first, second, third, {});
}

std::uint64_t now_ms() {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

void log_elapsed(mano_log_level level, mano_log_stage stage,
                 std::uint64_t start_ms) {
    log_record(level, stage, static_cast<std::int64_t>(now_ms() - start_ms));
}

} // namespace mano::inference
