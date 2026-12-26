#include "manotete/game/ui/bots_stats_caption.h"

#include <cstdint>
#include <memory>
#include <string>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/ui/label_cache.h"

namespace manotete::game::ui::detail {
namespace {
namespace key = engine::i18n::key;

/// The context token count as the footer reads it: plain below a thousand,
/// one decimal of K above, and a whole number of K without the decimal, so
/// 999 stays "999" while 1189 reads "1.2K" and 200000 reads "200K".
/// @param tokens Count or index used by tokens.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc when allocating state or buffers.
std::string bots_token_text(std::uint32_t tokens) {
    if (tokens < 1000U) {
        return std::to_string(tokens);
    }

    // Tenths of a K, rounded half up in integers, so the readout never
    // depends on the floating-point formatting locale.
    const std::uint32_t tenths = (tokens + 50U) / 100U;

    std::string text = std::to_string(tenths / 10U);

    if (tenths % 10U != 0U) {
        text += '.';
        text += static_cast<char>('0' + (tenths % 10U));
    }

    text += 'K';

    return text;
}
} // namespace

struct bots_stats_caption::impl {
    label_cache cache;
};

bots_stats_caption::bots_stats_caption() : impl_(std::make_unique<impl>()) {}

bots_stats_caption::~bots_stats_caption() = default;

bots_stats_caption &bots_stats_caption::instance() {
    static bots_stats_caption caption;
    return caption;
}

const std::string &bots_stats_caption::text(std::uint32_t context_tokens,
                                            std::uint32_t cache_permille) {
    std::uint64_t key =
        label_key_text(label_key_seed(), engine::i18n::locale::language());

    key = label_key_value(key, context_tokens);
    key = label_key_value(key, cache_permille);

    if (!impl_->cache.matches(key)) {
        const std::string permille_text = std::to_string(cache_permille / 10U);

        impl_->cache.store(key,
                           engine::i18n::format(key::botsStats,
                                                bots_token_text(context_tokens),
                                                permille_text));
    }

    return impl_->cache.text();
}
} // namespace manotete::game::ui::detail
