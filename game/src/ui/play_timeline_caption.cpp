#include "manotete/game/ui/play_timeline_caption.h"

#include <cstdint>
#include <memory>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/ui/label_cache.h"

namespace manotete::game::ui::detail {
struct play_timeline_caption::impl {
    label_cache cache;
};

play_timeline_caption::play_timeline_caption()
    : impl_(std::make_unique<impl>()) {}

play_timeline_caption::~play_timeline_caption() = default;

play_timeline_caption &play_timeline_caption::instance() {
    static play_timeline_caption caption;
    return caption;
}

const std::string &play_timeline_caption::text(timeline_marks marks) {
    const int shown_position = static_cast<int>(marks.position);
    const int shown_duration = static_cast<int>(marks.duration);

    std::uint64_t key =
        label_key_text(label_key_seed(), engine::i18n::locale::language());

    key = label_key_value(key, static_cast<std::uint64_t>(shown_position));
    key = label_key_value(key, static_cast<std::uint64_t>(shown_duration));

    if (!impl_->cache.matches(key)) {
        impl_->cache.store(
            key, engine::i18n::format(engine::i18n::key::playTimeline,
                                      shown_position, shown_duration));
    }

    return impl_->cache.text();
}
} // namespace manotete::game::ui::detail
