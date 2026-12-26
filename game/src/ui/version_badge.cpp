#include "manotete/game/ui/version_badge.h"

#include <cstdint>
#include <memory>
#include <string>

#include "manotete/game/ui/label_cache.h"

namespace manotete::game::ui::detail {
struct version_badge::impl {
    label_cache cache;
};

version_badge::version_badge() : impl_(std::make_unique<impl>()) {}

version_badge::~version_badge() = default;

version_badge &version_badge::instance() {
    static version_badge badge;
    return badge;
}

const std::string &version_badge::text(std::string_view version) {
    const std::uint64_t key = label_key_text(label_key_seed(), version);

    if (!impl_->cache.matches(key)) {
        impl_->cache.store(key, "V" + std::string(version));
    }

    return impl_->cache.text();
}
} // namespace manotete::game::ui::detail
