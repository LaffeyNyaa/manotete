#ifndef MANOTETE_INFERENCE_LOG_SINK_H
#define MANOTETE_INFERENCE_LOG_SINK_H

#include <cstdint>
#include <string_view>

#include "manotete/inference/api.h"

namespace manotete::inference {
using log_callback = manotete_log_callback;

/// Holds the callback the inference library forwards log records to.
class log_sink {
  public:
    static log_sink &instance();

    /// @param callback Callback receiving records, or null to disable logging.
    /// @param userdata Opaque value passed to `callback`.
    static void install(log_callback callback, void *userdata);

    /// @param level Importance of the record.
    /// @param stage Stage identifying the localized sentence.
    static void record(manotete_log_level level, manotete_log_stage stage);

    /// @param level Importance of the record.
    /// @param stage Stage identifying the localized sentence.
    /// @param text Path or model part name carried by the record.
    /// @throws std::bad_alloc when the message cannot be materialised.
    static void record(manotete_log_level level, manotete_log_stage stage,
                       std::string_view text);

    /// @param level Importance of the record.
    /// @param stage Stage identifying the localized sentence.
    /// @param first First integer value carried by the record.
    /// @param second Second integer value carried by the record.
    /// @param third Third integer value carried by the record.
    /// @throws std::bad_alloc when the message cannot be materialised.
    static void record(manotete_log_level level, manotete_log_stage stage,
                       std::int64_t first, std::int64_t second = 0,
                       std::int64_t third = 0);

    /// @param level Importance of the record.
    /// @param stage Stage identifying the localized sentence.
    /// @param start_ms Monotonic start timestamp from `log_sink::now_ms()`.
    /// @throws std::bad_alloc when the message cannot be materialised.
    static void elapsed(manotete_log_level level, manotete_log_stage stage,
                        std::uint64_t start_ms);

    /// @return Monotonic timestamp in milliseconds.
    [[nodiscard]] static std::uint64_t now_ms();

    /// @throws std::bad_alloc when the message cannot be materialised.
    void dispatch(manotete_log_level level, manotete_log_stage stage,
                  std::int64_t first, std::int64_t second, std::int64_t third,
                  std::string_view text) const;

  private:
    log_sink() = default;

    log_callback installed_callback_ = nullptr;
    void *installed_userdata_ = nullptr;
};
} // namespace manotete::inference

#endif // MANOTETE_INFERENCE_LOG_SINK_H
