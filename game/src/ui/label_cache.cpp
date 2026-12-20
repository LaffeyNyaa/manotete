#include "manotete/game/ui/label_cache.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/core/hash.h"

namespace manotete::game::ui {
std::uint64_t label_key_seed() { return engine::core::fnv1a_offset; }

std::uint64_t label_key_value(std::uint64_t key, std::uint64_t value) {
    return engine::core::fnv1a_bytes(&value, sizeof(value), {key});
}

std::uint64_t label_key_text(std::uint64_t key, std::string_view text) {
    return engine::core::fnv1a(text, key);
}

struct label_cache::impl {
    std::uint64_t key = 0;
    bool valid = false;
    std::string text;
};

label_cache::label_cache() : impl_(std::make_unique<impl>()) {}

label_cache::~label_cache() = default;

bool label_cache::matches(std::uint64_t key) const {
    return impl_->valid && impl_->key == key;
}

const std::string &label_cache::text() const { return impl_->text; }

void label_cache::store(std::uint64_t key, std::string value) {
    impl_->text = std::move(value);
    impl_->key = key;
    impl_->valid = true;
}
} // namespace manotete::game::ui
