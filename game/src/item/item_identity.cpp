#include "manotete/game/item/item_identity.h"

#include <cstdint>
#include <exception>
#include <format>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"

namespace manotete::game::item {
namespace {
constexpr std::string_view identity_file = "player_identity.txt";

std::string generate_uuid() {
    std::random_device device;

    std::mt19937_64 engine(static_cast<std::uint64_t>(device()) ^
                           (static_cast<std::uint64_t>(device()) << 32U));

    std::uniform_int_distribution<std::uint32_t> distribution(0U, 0xFFFFFFFFU);
    const std::uint32_t a = distribution(engine);
    const std::uint32_t b = distribution(engine);
    const std::uint32_t c = distribution(engine);
    const std::uint32_t d = distribution(engine);
    std::uint64_t high = (static_cast<std::uint64_t>(a) << 32U) | b;
    std::uint64_t low = (static_cast<std::uint64_t>(c) << 32U) | d;
    high = (high & 0xFFFFFFFFFFFF0FFFULL) | 0x0000000000004000ULL;
    low = (low & 0x3FFFFFFFFFFFFFFFULL) | 0x8000000000000000ULL;

    return std::format("{:08x}-{:04x}-{:04x}-{:04x}-{:012x}",
                       static_cast<std::uint32_t>(high >> 32U),
                       static_cast<std::uint32_t>((high >> 16U) & 0xFFFFU),
                       static_cast<std::uint32_t>(high & 0xFFFFU),
                       static_cast<std::uint32_t>(low >> 48U),
                       static_cast<std::uint64_t>(low & 0xFFFFFFFFFFFFULL));
}
} // namespace

item_identity::item_identity() {
    const engine::platform::paths paths;
    const std::string path = paths.user_join(identity_file);

    if (engine::platform::file::file_io::exists(path)) {
        std::string stored;

        try {
            stored = engine::platform::file::file_io::read_text(path);
        } catch (const std::exception &) {
            stored.clear();
        }

        while (!stored.empty() &&
               (stored.back() == '\n' || stored.back() == '\r' ||
                stored.back() == ' ' || stored.back() == '\t')) {
            stored.pop_back();
        }

        if (!stored.empty() && stored.size() <= 64U) {
            uuid_ = std::move(stored);
            return;
        }
    }

    uuid_ = generate_uuid();

    engine::platform::file::file_io::write_atomic_text(path, uuid_);
}

item_identity &item_identity::instance() {
    static item_identity value;
    return value;
}

const std::string &item_identity::uuid() const { return uuid_; }
} // namespace manotete::game::item
