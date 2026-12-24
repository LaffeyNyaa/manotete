#include "manotete/game/play/music_arbitrator.h"

#include <memory>

#include "manotete/engine/media/audio.h"

namespace manotete::game::play {
struct music_arbitrator::impl {
    const void *current_owner = nullptr;
};

music_arbitrator::music_arbitrator() : impl_(std::make_unique<impl>()) {}

music_arbitrator::~music_arbitrator() = default;

bool music_arbitrator::owned_by(const void *candidate) const {
    return impl_->current_owner == candidate;
}

bool music_arbitrator::free_or_owned_by(const void *candidate) const {
    return impl_->current_owner == nullptr || impl_->current_owner == candidate;
}

void music_arbitrator::claim(const void *candidate) {
    impl_->current_owner = candidate;
}

void music_arbitrator::release(const void *candidate) {
    if (impl_->current_owner == candidate) {
        impl_->current_owner = nullptr;
    }
}

void music_arbitrator::release_music(engine::media::audio &audio,
                                     const void *candidate) {
    if (!owned_by(candidate)) {
        return;
    }

    audio.stop_music();
    release(candidate);
}
} // namespace manotete::game::play
