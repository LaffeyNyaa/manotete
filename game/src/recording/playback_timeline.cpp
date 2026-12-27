#include "manotete/game/recording/playback_timeline.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"
#include "manotete/game/recording/definition.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/playback_output.h"
#include "manotete/game/recording/replay_state.h"
#include "manotete/game/recording/voice_clip_cache.h"

namespace manotete::game::recording {
namespace {
/// How far ahead of the playhead a voice is decoded, so it starts on time.
constexpr std::uint64_t voice_preload_ms = 2000;

/// Which voice to start and from what playhead time: both are plain counts, so
/// they travel as one request instead of an adjacent pair a caller could
/// transpose.
struct voice_start {
    std::size_t event = 0;
    std::uint64_t time_ms = 0;
};

/// How far the playhead already is inside a voice's recorded window; the clip
/// is trimmed by this much so its end stays on the recorded timeline.
/// @param voice Read-only voice_event borrowed for the call.
/// @param time_ms Count or index used by time ms.
/// @return Computed count or index.
std::uint64_t voice_offset_ms(const voice_event &voice, std::uint64_t time_ms) {
    if (time_ms <= voice.start_ms) {
        return 0;
    }

    return std::min(time_ms - voice.start_ms, voice.duration_ms);
}
} // namespace

struct playback_timeline::impl {
    engine::core::task_pool *workers = nullptr;
    engine::media::audio *audio = nullptr;
    std::string directory;
    std::shared_ptr<voice_decode_sink> sink;
    const void *owner = nullptr;

    std::shared_ptr<const replay_source> source;

    /// Voice events by recorded start, so a journal line stamped when its
    /// encoding finished can never shift the audio off the timeline.
    std::vector<std::size_t> schedule;

    std::size_t preload_cursor = 0;
    std::size_t start_cursor = 0;

    std::uint64_t epoch = 0;
    std::size_t seek_decodes = 0;

    std::map<std::size_t, std::shared_ptr<const engine::media::clip>> ready;
    std::map<std::size_t, bool> due;
    std::vector<std::size_t> pending;
    std::vector<std::uint64_t> voice_ends;

    void accept_result(voice_decode_result &result, const play::room &room,
                       std::uint64_t time_ms);

    void reset_cursors(std::uint64_t time_ms);

    [[nodiscard]] std::uint64_t start_of(std::size_t event_index) const;

    void preload(const play::room &room, std::size_t event);

    void start_voice(const play::room &room, const voice_start &start);

    void start_clip(const play::room &room, std::size_t event_index,
                    const engine::media::clip &clip,
                    std::uint64_t offset_ms) const;

    bool submit(std::size_t event, const std::string &path, bool for_seek,
                std::uint64_t offset_ms);
};

void playback_timeline::impl::accept_result(voice_decode_result &result,
                                            const play::room &room,
                                            std::uint64_t time_ms) {
    if (result.for_seek) {
        if (result.epoch != epoch) {
            return;
        }

        if (seek_decodes > 0) {
            --seek_decodes;
        }

        if (!result.ok || result.clip == nullptr || source == nullptr ||
            result.event >= source->events.size()) {
            return;
        }

        const event &value = source->events.at(result.event);

        if (value.kind == event_kind::Voice) {
            start_clip(room, result.event, *result.clip, 0);
        }

        return;
    }

    const auto queued = std::ranges::find(pending, result.event);

    if (queued != pending.end()) {
        pending.erase(queued);
    }

    if (result.epoch != epoch) {
        return;
    }

    const auto waiting = due.find(result.event);

    if (waiting == due.end()) {
        if (result.ok && result.clip != nullptr && source != nullptr &&
            result.event < source->events.size()) {
            ready[result.event] = std::move(result.clip);
        }

        return;
    }

    due.erase(waiting);

    if (!result.ok || result.clip == nullptr || source == nullptr ||
        result.event >= source->events.size()) {
        return;
    }

    const event &value = source->events.at(result.event);

    if (value.kind != event_kind::Voice) {
        return;
    }

    const std::uint64_t offset = voice_offset_ms(value.voice, time_ms);

    if (offset >= value.voice.duration_ms) {
        return;
    }

    start_clip(room, result.event, *result.clip, offset);
}

void playback_timeline::impl::reset_cursors(std::uint64_t time_ms) {
    const auto first = std::ranges::upper_bound(
        schedule, time_ms, [this](std::uint64_t value, std::size_t index) {
            return value < start_of(index);
        });

    preload_cursor = static_cast<std::size_t>(first - schedule.begin());
    start_cursor = preload_cursor;
}

std::uint64_t playback_timeline::impl::start_of(std::size_t event_index) const {
    return source->events.at(event_index).voice.start_ms;
}

void playback_timeline::impl::preload(const play::room &room,
                                      std::size_t event_index) {
    if (ready.contains(event_index) || due.contains(event_index) ||
        std::ranges::find(pending, event_index) != pending.end()) {
        return;
    }

    const voice_event &voice = source->events.at(event_index).voice;

    if (!play::audible(room, voice.scene, room.current_scene())) {
        return;
    }

    const std::string path = definition::voice_path(directory, voice.file);

    if (sink->cache->find(path) != nullptr) {
        return;
    }

    submit(event_index, path, false, 0);
}

void playback_timeline::impl::start_voice(const play::room &room,
                                          const voice_start &start) {
    const std::size_t event_index = start.event;
    const std::uint64_t time_ms = start.time_ms;

    const voice_event &voice = source->events.at(event_index).voice;

    if (!play::audible(room, voice.scene, room.current_scene())) {
        return;
    }

    const std::uint64_t offset = voice_offset_ms(voice, time_ms);

    if (offset >= voice.duration_ms) {
        return;
    }

    voice_ends.push_back(voice.start_ms + voice.duration_ms);

    const auto stored = ready.find(event_index);

    if (stored != ready.end()) {
        std::shared_ptr<const engine::media::clip> clip =
            std::move(stored->second);

        ready.erase(stored);
        start_clip(room, event_index, *clip, offset);
        return;
    }

    const std::string path = definition::voice_path(directory, voice.file);

    if (const std::shared_ptr<const engine::media::clip> cached =
            sink->cache->find(path);
        cached != nullptr) {
        start_clip(room, event_index, *cached, offset);
        return;
    }

    // A decode already queued still delivers the clip, so the utterance is due
    // whether this call queued it or an earlier one did.
    if (std::ranges::find(pending, event_index) != pending.end() ||
        submit(event_index, path, false, 0)) {
        due[event_index] = true;
    }
}

void playback_timeline::impl::start_clip(const play::room &room,
                                         std::size_t event_index,
                                         const engine::media::clip &clip,
                                         std::uint64_t offset_ms) const {
    const event &value = source->events.at(event_index);

    if (value.kind != event_kind::Voice) {
        return;
    }

    playback_output::append_timeline_voice(audio, room, value.voice, clip,
                                           offset_ms, owner);
}

bool playback_timeline::impl::submit(std::size_t event, const std::string &path,
                                     bool for_seek, std::uint64_t offset_ms) {
    const std::uint64_t current_epoch = epoch;

    const bool queued = playback_decode::submit_voice_decode(
        *workers, sink, event, current_epoch, path, for_seek, offset_ms);

    if (!queued) {
        return false;
    }

    if (for_seek) {
        ++seek_decodes;
    } else {
        pending.push_back(event);
    }

    return true;
}

playback_timeline::playback_timeline(engine::core::task_pool &workers,
                                     engine::media::audio *audio,
                                     std::string directory,
                                     std::shared_ptr<voice_decode_sink> sink,
                                     const void *owner)
    : impl_(std::make_unique<impl>()) {
    impl_->workers = &workers;
    impl_->audio = audio;
    impl_->directory = std::move(directory);
    impl_->sink = std::move(sink);
    impl_->owner = owner;
}

playback_timeline::~playback_timeline() = default;

void playback_timeline::attach(std::shared_ptr<const replay_source> source) {
    impl_->source = std::move(source);

    impl_->schedule.clear();
    impl_->preload_cursor = 0;
    impl_->start_cursor = 0;

    if (impl_->source != nullptr) {
        impl_->schedule = impl_->source->voice_schedule;
    }
}

void playback_timeline::update(const play::room &room, std::uint64_t time_ms) {
    if (impl_->source == nullptr) {
        return;
    }

    const std::uint64_t limit = time_ms + voice_preload_ms;

    while (impl_->preload_cursor < impl_->schedule.size() &&
           impl_->start_of(impl_->schedule.at(impl_->preload_cursor)) <=
               limit) {
        impl_->preload(room, impl_->schedule.at(impl_->preload_cursor));
        ++impl_->preload_cursor;
    }

    while (impl_->start_cursor < impl_->schedule.size() &&
           impl_->start_of(impl_->schedule.at(impl_->start_cursor)) <=
               time_ms) {
        impl_->start_voice(room,
                           {
                               .event = impl_->schedule.at(impl_->start_cursor),
                               .time_ms = time_ms,
                           });

        ++impl_->start_cursor;
    }

    impl_->voice_ends.erase(
        std::remove_if(impl_->voice_ends.begin(), impl_->voice_ends.end(),
                       [time_ms](std::uint64_t end) { return end <= time_ms; }),
        impl_->voice_ends.end());
}

void playback_timeline::resume(const play::room &room, std::uint64_t time_ms,
                               const std::vector<std::size_t> &voices) {
    if (impl_->source == nullptr) {
        return;
    }

    impl_->reset_cursors(time_ms);

    for (std::size_t index : voices) {
        if (index >= impl_->source->events.size()) {
            continue;
        }

        const event &value = impl_->source->events.at(index);

        if (value.kind != event_kind::Voice || value.voice.duration_ms == 0) {
            continue;
        }

        const std::uint64_t offset = voice_offset_ms(value.voice, time_ms);

        if (offset >= value.voice.duration_ms) {
            continue;
        }

        if (!play::audible(room, value.voice.scene, room.current_scene())) {
            continue;
        }

        impl_->voice_ends.push_back(value.voice.start_ms +
                                    value.voice.duration_ms);

        const std::string path =
            definition::voice_path(impl_->directory, value.voice.file);

        if (const std::shared_ptr<const engine::media::clip> cached =
                impl_->sink->cache->find(path);
            cached != nullptr) {
            impl_->start_clip(room, index, *cached, offset);
            continue;
        }

        impl_->submit(index, path, true, offset);
    }
}

void playback_timeline::accept(voice_decode_result &result,
                               const play::room &room, std::uint64_t time_ms) {
    impl_->accept_result(result, room, time_ms);
}

void playback_timeline::stop() {
    ++impl_->epoch;
    impl_->ready.clear();
    impl_->due.clear();
    impl_->pending.clear();
    impl_->voice_ends.clear();
    impl_->seek_decodes = 0;
}

bool playback_timeline::busy() const { return impl_->seek_decodes > 0; }

bool playback_timeline::active(std::uint64_t time_ms) const {
    return std::ranges::any_of(impl_->voice_ends, [time_ms](std::uint64_t end) {
        return time_ms < end;
    });
}
} // namespace manotete::game::recording
