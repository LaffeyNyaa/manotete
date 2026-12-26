#include "manotete/game/recording/voice_clip_cache.h"

#include <cstddef>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

#include "manotete/engine/media/audio.h"

namespace manotete::game::recording::playback_detail {
namespace {
/// Decoded clips kept for re-playback after a seek.
constexpr std::size_t voice_cache_limit = 8;
} // namespace

struct voice_clip_cache::impl {
    std::mutex mutex;

    std::deque<
        std::pair<std::string, std::shared_ptr<const engine::media::clip>>>
        entries;
};

voice_clip_cache::voice_clip_cache() : impl_(std::make_unique<impl>()) {}

voice_clip_cache::~voice_clip_cache() = default;

std::shared_ptr<const engine::media::clip>
voice_clip_cache::find(const std::string &path) {
    const std::scoped_lock lock(impl_->mutex);

    for (const auto &entry : impl_->entries) {
        if (entry.first == path) {
            return entry.second;
        }
    }

    return nullptr;
}

void voice_clip_cache::insert(const std::string &path,
                              std::shared_ptr<const engine::media::clip> clip) {
    const std::scoped_lock lock(impl_->mutex);

    for (auto &entry : impl_->entries) {
        if (entry.first == path) {
            entry.second = std::move(clip);
            return;
        }
    }

    impl_->entries.emplace_back(path, std::move(clip));

    while (impl_->entries.size() > voice_cache_limit) {
        impl_->entries.pop_front();
    }
}
} // namespace manotete::game::recording::playback_detail
