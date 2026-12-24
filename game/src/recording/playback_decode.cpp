#include "manotete/game/recording/playback_decode.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/recording/replay_state.h"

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

namespace {
void push_result(const std::shared_ptr<voice_decode_sink> &sink,
                 std::shared_ptr<voice_decode_result> result) {
    const std::scoped_lock lock(sink->mutex);
    sink->results.push_back(std::move(result));
}

/// Decodes one recorded voice; a seek result keeps only the part from the
/// target on. Runs on a worker thread.
/// @param sink Read-only std::shared_ptr<voice_decode_sink> borrowed for the
/// call.
/// @param event Count or index used by event.
/// @param path Game-form path using forward slashes.
/// @param epoch Count or index used by epoch.
/// @param for_seek True to enable for seek; false to leave it off.
/// @param offset_ms Count or index used by offset ms.
/// @param history True to enable history; false to leave it off.
/// @param utterance Count or index used by utterance.
/// @throws std::bad_alloc when allocating, formatting or logging.
void run_voice_job(const std::shared_ptr<voice_decode_sink> &sink,
                   std::size_t event, const std::string &path,
                   std::uint64_t epoch, bool for_seek, std::uint64_t offset_ms,
                   bool history, std::uint32_t utterance) {
    auto result = std::make_shared<voice_decode_result>();
    result->event = event;
    result->epoch = epoch;
    result->for_seek = for_seek;
    result->history = history;
    result->utterance = utterance;

    try {
        engine::media::clip decoded = engine::media::decode(path);

        if (decoded.samples.empty()) {
            engine::core::log_warning(
                engine::i18n::key::logVoiceSampleReadFailed, path.c_str());
        } else {
            auto full =
                std::make_shared<engine::media::clip>(std::move(decoded));

            std::shared_ptr<const engine::media::clip> stored = full;
            sink->cache->insert(path, std::move(stored));

            if (for_seek) {
                auto trimmed = std::make_shared<engine::media::clip>(
                    trim_voice(*full, offset_ms));

                if (!trimmed->samples.empty()) {
                    result->ok = true;
                    result->clip = std::move(trimmed);
                }
            } else {
                result->ok = true;
                result->clip = std::move(full);
            }
        }
    } catch (const std::exception &) {
        engine::core::log_warning(engine::i18n::key::logVoiceSampleReadFailed,
                                  path.c_str());
    }

    push_result(sink, std::move(result));
}
} // namespace

bool playback_decode::submit_voice_decode(
    engine::core::task_pool &workers,
    const std::shared_ptr<voice_decode_sink> &sink, std::size_t event,
    std::uint64_t epoch, std::string path, bool for_seek,
    std::uint64_t offset_ms, bool history, std::uint32_t utterance) {
    return workers.submit({
        .work =
            [sink, event, path = std::move(path), epoch, for_seek, offset_ms,
             history, utterance] {
                run_voice_job(sink, event, path, epoch, for_seek, offset_ms,
                              history, utterance);
            },
        .discard = {},
    });
}

std::deque<std::shared_ptr<voice_decode_result>>
take_decode_results(const std::shared_ptr<voice_decode_sink> &sink) {
    std::deque<std::shared_ptr<voice_decode_result>> results;

    const std::scoped_lock lock(sink->mutex);
    results.swap(sink->results);

    return results;
}

void append_decode_results(
    const std::shared_ptr<voice_decode_sink> &sink,
    const std::deque<std::shared_ptr<voice_decode_result>> &results) {
    if (results.empty()) {
        return;
    }

    const std::scoped_lock lock(sink->mutex);

    for (const std::shared_ptr<voice_decode_result> &result : results) {
        sink->results.push_back(result);
    }
}
} // namespace manotete::game::recording::playback_detail
