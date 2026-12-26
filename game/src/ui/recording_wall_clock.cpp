#include "manotete/game/ui/recording_wall_clock.h"

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <format>
#include <string>
#include <unordered_map>

namespace manotete::game::ui::detail {
namespace {
/// Formats one instant in the machine's local time, falling back to UTC when
/// the local conversion is refused.
/// @param epoch_ms Instant in milliseconds since the Unix epoch.
/// @return The formatted stamp.
/// @throws std::bad_alloc when formatting or allocating state.
std::string format_wall_clock(std::int64_t epoch_ms) {
    const auto seconds = static_cast<std::time_t>(epoch_ms / 1000);
    std::tm broken{};

#ifdef _WIN32
    if (localtime_s(&broken, &seconds) != 0) {
        (void)gmtime_s(&broken, &seconds);
    }
#else
    if (localtime_r(&seconds, &broken) == nullptr) {
        gmtime_r(&seconds, &broken);
    }
#endif

    return std::format("{:04}-{:02}-{:02} {:02}:{:02}", broken.tm_year + 1900,
                       broken.tm_mon + 1, broken.tm_mday, broken.tm_hour,
                       broken.tm_min);
}

constexpr std::size_t memo_limit = 1024;
} // namespace

struct recording_wall_clock::impl {
    std::unordered_map<std::int64_t, std::string> entries;
};

recording_wall_clock &recording_wall_clock::instance() {
    static recording_wall_clock clocks;
    return clocks;
}

recording_wall_clock::recording_wall_clock()
    : impl_(std::make_unique<impl>()) {}

recording_wall_clock::~recording_wall_clock() = default;

std::string recording_wall_clock::text(std::int64_t epoch_ms) {
    const auto found = impl_->entries.find(epoch_ms);

    if (found != impl_->entries.end()) {
        return found->second;
    }

    const std::string stamp = format_wall_clock(epoch_ms);

    if (impl_->entries.size() >= memo_limit) {
        impl_->entries.clear();
    }

    impl_->entries.emplace(epoch_ms, stamp);

    return stamp;
}
} // namespace manotete::game::ui::detail
