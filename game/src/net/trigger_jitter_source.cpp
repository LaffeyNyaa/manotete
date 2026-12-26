#include "manotete/game/net/trigger_jitter_source.h"

#include <cstdint>
#include <random>

namespace manotete::game::net::detail {
namespace {
/// The window every bot trigger delay falls in.
constexpr std::uint64_t trigger_jitter_min_ms = 1000;

constexpr std::uint64_t trigger_jitter_max_ms = 3000;
} // namespace

struct trigger_jitter_source::impl {
    std::mt19937_64 generator{std::random_device{}()};
};

trigger_jitter_source::trigger_jitter_source()
    : impl_(std::make_unique<impl>()) {}

trigger_jitter_source::~trigger_jitter_source() = default;

[[nodiscard]] trigger_jitter_source &trigger_jitter_source::instance() {
    static trigger_jitter_source source;
    return source;
}

[[nodiscard]] std::uint64_t trigger_jitter_source::draw() {
    return std::uniform_int_distribution<std::uint64_t>(
        trigger_jitter_min_ms, trigger_jitter_max_ms)(impl_->generator);
}
} // namespace manotete::game::net::detail
